#include "file_transfer.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QTimer>
#include <QUuid>
#include <memory>
#ifdef Q_OS_UNIX
#include <signal.h>
#endif
namespace exagent::ssh {
namespace {
void stop(QProcess *process) {
#ifdef Q_OS_UNIX
  // 每项任务独占会话；终止整个任务组，避免留下SSH/SFTP子进程继续传输。
  const auto pid = process->processId();
  if (pid > 0)
    ::kill(-pid, SIGKILL);
#endif
  process->kill();
}
} // namespace
FileTransfer::~FileTransfer() {
  for (auto *process : m_processes) {
    disconnect(process, nullptr, this, nullptr);
    stop(process);
    process->waitForFinished(1000);
  }
}

FileTransfer::FileTransfer(control::Host &host, Service &ssh)
    : QObject(&ssh), m_ssh(ssh) {
  QFile worker(":/ssh-workspace/transfer_worker.py");
  if (worker.open(QIODevice::ReadOnly))
    m_worker = QString::fromUtf8(worker.readAll());
  host.add("ssh.transfer", {"workspace", "file", "local", "direction"},
           [this](const QJsonObject &p, QString *e) { return start(p, e); });
  host.add("ssh.transfer-request", {"id"},
           [this](const QJsonObject &p, QString *e) {
             if (!m_jobs.contains(p["id"].toString())) {
               *e = QStringLiteral("传输记录不存在或属于其他实例。");
               return QJsonObject{};
             }
             return m_jobs.value(p["id"].toString());
           });
  host.add("ssh.transfer-cancel", {"id"},
           [this](const QJsonObject &p, QString *e) {
             auto *process = m_processes.value(p["id"].toString());
             if (!process) {
               *e = QStringLiteral("传输已结束或不属于当前实例。");
               return QJsonObject{};
             }
             // 终止本机传输不会删除两端暂存资料，也不自动重放可能已发布的操作。
             process->setProperty("cancelled", true);
             stop(process);
             return QJsonObject{{"id", p["id"]}};
           });
}
QJsonObject FileTransfer::start(const QJsonObject &p, QString *e) {
  const auto workspace = m_ssh.workspaceProfile(p["workspace"].toString());
  const auto profile = m_ssh.profile(workspace["host"].toString());
  const auto local = p["local"].toString(), name = p["file"].toString();
  if (profile.isEmpty() || m_worker.isEmpty() ||
      !ipc::integer(p["direction"], 1, 2) || !QFileInfo(local).isAbsolute() ||
      local.size() > 4096 || local.contains(QChar::Null) || name.isEmpty() ||
      name.size() > 4096 || m_processes.size() >= 2 || m_jobs.size() >= 128) {
    *e = QStringLiteral(
        "传输参数无效或任务达到上限；请使用已绑定工作区及绝对本地路径。");
    return {};
  }
  const auto python = QStandardPaths::findExecutable("python3");
  if (python.isEmpty()) {
    *e = QStringLiteral("未找到Python3传输运行时。");
    return {};
  }
  const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
  // 下载缓存放在目标目录，确保排他硬链接发布无需跨文件系统覆盖或复制。
  const auto parent =
      p["direction"].toInt() == 2
          ? QFileInfo(local).absolutePath()
          : QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) +
                "/ssh/transfers";
  if (QFileInfo(parent).isSymLink() || !QDir().mkpath(parent)) {
    *e = QStringLiteral("传输暂存目录不可用。");
    return {};
  }
  const auto cache = parent + "/.ex-transfer-" + id;
  QJsonObject request{{"id", id},
                      {"root", workspace["path"]},
                      {"alias", profile["alias"]},
                      {"config", profile["config"]},
                      {"local", local},
                      {"file", name},
                      {"direction", p["direction"]},
                      {"cache", cache}};
  auto *process = new QProcess(this);
#ifdef Q_OS_UNIX
  process->setUnixProcessParameters(
      QProcess::UnixProcessFlag::CreateNewSession);
#else
  process->deleteLater();
  *e = QStringLiteral("当前平台暂不支持隔离SFTP任务进程组。");
  return {};
#endif
  process->setProgram(python);
  process->setArguments({"-c", m_worker});
  auto output = std::make_shared<QByteArray>();
  auto done = std::make_shared<bool>(false);
  m_jobs[id] = {{"id", id},
                {"state", 0},
                {"file", name},
                {"local", local},
                {"cache", cache}};
  m_processes[id] = process;
  auto finish = [this, process, id, output, done](const QString &failure) {
    if (*done)
      return;
    *done = true;
    const auto response = QJsonDocument::fromJson(*output).object();
    QString error = failure;
    if (error.isEmpty() && (process->exitStatus() != QProcess::NormalExit ||
                            process->exitCode() != 0 || response["ok"] != true))
      error = response["error"].toString(
          QStringLiteral("传输中断，发布状态待核对；两端暂存资料保留。"));
    if (process->property("cancelled").toBool())
      error = QStringLiteral(
          "传输已停止；远端可能已完成发布，请核对后再操作，暂存资料保留。");
    auto row = m_jobs[id];
    row["state"] = error.isEmpty() ? 2 : 3;
    row["error"] = error;
    row["result"] = response["result"];
    m_jobs[id] = row;
    m_processes.remove(id);
    process->deleteLater();
  };
  connect(process, &QProcess::started, this, [process, request] {
    process->write(QJsonDocument(request).toJson(QJsonDocument::Compact));
    process->closeWriteChannel();
  });
  connect(process, &QProcess::readyReadStandardOutput, this,
          [process, output, finish] {
            output->append(process->readAllStandardOutput());
            if (output->size() > 16384) {
              stop(process);
              finish(QStringLiteral("传输响应超过容量，状态待核对。"));
            }
          });
  connect(process, &QProcess::readyReadStandardError, this,
          [process] { process->readAllStandardError(); });
  connect(process, &QProcess::finished, this,
          [process, output, finish](int, QProcess::ExitStatus) {
            output->append(process->readAllStandardOutput());
            finish({});
          });
  connect(process, &QProcess::errorOccurred, this,
          [finish](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart)
              finish(QStringLiteral("传输工作进程无法启动。"));
          });
  QTimer::singleShot(1000000, process, [process, finish] {
    stop(process);
    finish(QStringLiteral("传输超时，发布状态待核对，暂存资料保留。"));
  });
  process->start();
  return {{"id", id}, {"state", 0}};
}
} // namespace exagent::ssh
