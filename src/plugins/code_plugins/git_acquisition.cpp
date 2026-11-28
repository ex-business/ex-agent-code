#include "git_acquisition.h"
#include "package.h"
#include "plugins/plugin_lifecycle/manifest.h"
#include "worker_session.h"
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonDocument>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <QtConcurrent>
#ifdef Q_OS_UNIX
#include <signal.h>
#endif
namespace exagent::plugins {
bool loopbackCatalog(const QString &url) {
  auto u = QUrl(url);
  return u.host() == "127.0.0.1" || u.host() == "::1";
}
bool allowedCatalogUrl(const QString &url) {
  auto u = QUrl(url);
  return url.size() <= 4096 && u.isValid() && !u.host().isEmpty() &&
         u.userInfo().isEmpty() && u.query().isEmpty() &&
         u.fragment().isEmpty() &&
         (u.scheme() == "https" ||
          (u.scheme() == "http" && loopbackCatalog(url)));
}
bool allowedGitUrl(const QString &url, bool local) {
  auto u = QUrl(url);
  if (url.size() > 4096 || !u.userInfo().isEmpty() || !u.query().isEmpty() ||
      !u.fragment().isEmpty())
    return false;
  if (local && u.isLocalFile())
    return QFileInfo(u.toLocalFile()).isAbsolute() &&
           QFileInfo(u.toLocalFile()).isDir();
  return u.isValid() && u.scheme() == "https" && !u.host().isEmpty();
}
GitAcquisition::GitAcquisition(QString root, QString url, QString commit,
                               QObject *parent)
    : QObject(parent), m_root(std::move(root)), m_url(std::move(url)),
      m_commit(std::move(commit)) {
  m_timeout.setSingleShot(true);
  m_monitor.setInterval(200);
  connect(&m_timeout, &QTimer::timeout, this, [this] {
    fail(QStringLiteral("Git插件获取超过90秒，候选数据已保留。"));
  });
  connect(&m_monitor, &QTimer::timeout, this, &GitAcquisition::monitor);
  connect(&m_process, &QProcess::readyReadStandardOutput, this, [this] {
    m_output += m_process.readAllStandardOutput();
    if (m_output.size() > m_limit)
      fail(QStringLiteral("Git对象超过本步骤容量限制。"));
  });
  connect(&m_process, &QProcess::readyReadStandardError, this,
          [this] { m_process.readAllStandardError(); });
  connect(&m_process, &QProcess::errorOccurred, this,
          [this](QProcess::ProcessError e) {
            if (e == QProcess::FailedToStart)
              fail(QStringLiteral("无法启动Git获取进程。"));
          });
  connect(
      &m_process, &QProcess::finished, this,
      [this](int code, QProcess::ExitStatus status) {
        if (m_done)
          return;
        m_output += m_process.readAllStandardOutput();
        if (code != 0 || status != QProcess::NormalExit ||
            m_output.size() > m_limit) {
          fail(QStringLiteral("Git对象获取失败或超过容量，未执行仓库代码。"));
          return;
        }
        step();
      });
}
GitAcquisition::~GitAcquisition() {
  m_done = true;
  disconnect(&m_process, nullptr, this, nullptr);
  kill();
}
void GitAcquisition::kill() {
#ifdef Q_OS_UNIX
  if (m_process.processId() > 0)
    ::kill(-pid_t(m_process.processId()), SIGKILL);
#endif
  m_process.kill();
  m_process.waitForFinished(300);
}
void GitAcquisition::fail(QString error) {
  if (m_done)
    return;
  m_done = true;
  m_timeout.stop();
  m_monitor.stop();
  kill();
  emit finished({}, error);
}
void GitAcquisition::cancel() {
  fail(QStringLiteral("用户取消了获取，候选文件保留且未安装。"));
}
void GitAcquisition::monitor() {
  quint64 size = 0;
  int count = 0;
  QDirIterator it(m_root, QDir::Files | QDir::NoDotAndDotDot,
                  QDirIterator::Subdirectories);
  while (it.hasNext()) {
    it.next();
    if (++count > 2048 ||
        (size += it.fileInfo().size()) > 64ULL * 1024 * 1024) {
      fail(QStringLiteral("Git候选超过2048文件或64MiB，获取已停止。"));
      return;
    }
  }
  if (workerMemory(m_process.processId()) > 512ULL * 1024 * 1024)
    fail(QStringLiteral("Git进程超过512MiB预算，获取已停止。"));
}
void GitAcquisition::start() {
  m_git = QStandardPaths::findExecutable("git");
  if (m_git.isEmpty() || !allowedGitUrl(m_url, true) ||
      !QRegularExpression("^[a-f0-9]{40}([a-f0-9]{24})?$")
           .match(m_commit)
           .hasMatch()) {
    fail(QStringLiteral(
        "Git地址或固定commit无效；仅支持HTTPS或显式本地file仓库。"));
    return;
  }
  if (!QDir().mkpath(m_root) || QFileInfo(m_root).isSymLink() ||
      QFileInfo(m_root).canonicalFilePath() != m_root ||
      !QFile::setPermissions(m_root, QFile::ReadOwner | QFile::WriteOwner |
                                         QFile::ExeOwner)) {
    fail(QStringLiteral("无法建立私有获取目录。"));
    return;
  }
  m_candidate = m_root + "/candidate";
  QDir().mkpath(m_candidate);
  QDir().mkpath(m_root + "/empty-template");
  auto env = QProcessEnvironment::systemEnvironment();
  for (auto key : env.keys())
    if (key.startsWith("GIT_"))
      env.remove(key);
  env.insert("GIT_CONFIG_NOSYSTEM", "1");
  env.insert("GIT_CONFIG_GLOBAL", QProcess::nullDevice());
  env.insert("GIT_TERMINAL_PROMPT", "0");
  env.insert("GIT_ASKPASS", QProcess::nullDevice());
  m_process.setProcessEnvironment(env);
#ifdef Q_OS_UNIX
  m_process.setUnixProcessParameters(
      QProcess::UnixProcessFlag::CreateNewSession);
#endif
  m_timeout.start(90000);
  m_monitor.start();
  m_stage = 0;
  run({"init", "--bare", m_root + "/objects"}, 65536);
}
void GitAcquisition::run(QStringList args, int limit) {
  m_output.clear();
  m_limit = limit;
  QStringList safe{"-c",
                   "core.hooksPath=" + m_root + "/empty-template",
                   "-c",
                   "init.templateDir=" + m_root + "/empty-template",
                   "-c",
                   "protocol.allow=never",
                   "-c",
                   "protocol.https.allow=always",
                   "-c",
                   QString("protocol.file.allow=") +
                       (QUrl(m_url).isLocalFile() ? "always" : "never"),
                   "-c",
                   "core.sshCommand=false",
                   "-c",
                   "credential.helper="};
  safe += args;
  m_process.start(m_git, safe);
}
void GitAcquisition::step() {
  if (m_stage == 0) {
    m_stage = 1;
    emit progress(QStringLiteral("正在获取固定Git提交，不检出或执行仓库文件"));
    run({"-C", m_root + "/objects", "fetch", "--no-tags",
         "--no-recurse-submodules", "--depth=1", m_url, m_commit},
        65536);
    return;
  }
  if (m_stage == 1) {
    m_stage = 2;
    run({"-C", m_root + "/objects", "cat-file", "blob",
         m_commit + ":ex-plugin.json"},
        262144);
    return;
  }
  if (m_stage == 2) {
    QString error;
    m_manifest =
        validateManifest(QJsonDocument::fromJson(m_output).object(), &error);
    if (m_manifest.isEmpty() || m_manifest["execution"].toInt() != Code) {
      fail(error.isEmpty() ? QStringLiteral("Git安装首版只接收API2代码插件。")
                           : error);
      return;
    }
    m_files = m_manifest["files"].toObject().keys();
    m_files.prepend("ex-plugin.json");
    QSaveFile f(m_candidate + "/ex-plugin.json");
    if (!f.open(QIODevice::WriteOnly) ||
        !f.setPermissions(QFile::ReadOwner | QFile::WriteOwner) ||
        f.write(m_output) != m_output.size() || !f.commit()) {
      fail(QStringLiteral("无法保存获取的插件清单。"));
      return;
    }
    m_file = 1;
    m_stage = 3;
  } else if (m_stage == 3) {
    if (!m_output.startsWith("100644 blob ") &&
        !m_output.startsWith("100755 blob ")) {
      fail(QStringLiteral("插件资源不能是符号链接、目录或子模块。"));
      return;
    }
    m_stage = 4;
    run({"-C", m_root + "/objects", "cat-file", "blob",
         m_commit + ':' + m_files[m_file]},
        2 * 1024 * 1024);
    return;
  } else if (m_stage == 4) {
    const auto path = m_candidate + '/' + m_files[m_file];
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
      fail(QStringLiteral("无法保存候选资源目录。"));
      return;
    }
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) ||
        !f.setPermissions(QFile::ReadOwner | QFile::WriteOwner) ||
        f.write(m_output) != m_output.size() || !f.commit()) {
      fail(QStringLiteral("候选资源保存失败。"));
      return;
    }
    m_file++;
    m_stage = 3;
  }
  if (m_file >= m_files.size()) {
    m_monitor.stop();
    auto watcher = new QFutureWatcher<QJsonObject>(this);
    connect(watcher, &QFutureWatcher<QJsonObject>::finished, this,
            [this, watcher] {
              auto result = watcher->result();
              watcher->deleteLater();
              if (m_done)
                return;
              if (!result["ok"].toBool()) {
                fail(result["error"].toString());
                return;
              }
              m_done = true;
              m_timeout.stop();
              emit finished({{"directory", m_candidate},
                             {"manifest", m_manifest},
                             {"hash", manifestHash(m_manifest)},
                             {"commit", m_commit}},
                            {});
            });
    watcher->setFuture(
        QtConcurrent::run([candidate = m_candidate, manifest = m_manifest] {
          QString error;
          bool ok = freezePackage(candidate, manifest, &error);
          return QJsonObject{{"ok", ok}, {"error", error}};
        }));
    return;
  }
  run({"-C", m_root + "/objects", "ls-tree", "-z", m_commit, "--",
       m_files[m_file]},
      4096);
}
} // namespace exagent::plugins
