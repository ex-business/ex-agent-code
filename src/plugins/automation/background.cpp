#include "background.h"
#include "plugins/workbench_control/control_cli.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>
#include <cstdio>
#ifdef Q_OS_UNIX
#include <cerrno>
#include <signal.h>
#endif
namespace exagent::automation {
namespace {
QString root() {
  return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
}
bool lockOwned(const QString &path) {
  QLockFile lock(path);
  qint64 pid = 0;
  QString host, application;
  if (!lock.getLockInfo(&pid, &host, &application) || pid <= 0)
    return false;
#ifdef Q_OS_UNIX
  return ::kill(pid_t(pid), 0) == 0 || errno == EPERM;
#else
  return true;
#endif
}
QString program() { return QCoreApplication::applicationFilePath(); }
QJsonObject rpc(QString method) {
  QProcess p;
  p.start(program(),
          {"control", "--endpoint", control::descriptorPath(), method, "{}"});
  if (!p.waitForFinished(5000)) {
    p.kill();
    p.waitForFinished();
    return {};
  }
  return QJsonDocument::fromJson(p.readAllStandardOutput()).object();
}
bool startSupervisor(QString *error) {
  const auto log = root() + "/automation-background.log";
  QFile file(log);
  if (QFileInfo(log).isSymLink() ||
      !file.open(QIODevice::WriteOnly | QIODevice::Append) ||
      !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner)) {
    *error = QStringLiteral("后台日志无法安全打开。");
    return false;
  }
  file.close();
  QProcess process;
  process.setProgram(program());
  process.setArguments({"--automation-supervisor"});
  process.setProcessChannelMode(QProcess::MergedChannels);
  process.setStandardOutputFile(log, QIODevice::Append);
  process.setStandardInputFile(QProcess::nullDevice());
  if (!process.startDetached()) {
    *error = QStringLiteral("无法启动独立自动化监督进程。");
    return false;
  }
  return true;
}

} // namespace
QString backgroundFile() { return root() + "/automation-background.json"; }
QJsonObject backgroundSettings(QString *error) {
  QFile f(backgroundFile());
  if (!f.exists() && !QFileInfo(backgroundFile()).isSymLink())
    return {{"version", 1}, {"enabled", 0}};
  if (QFileInfo(backgroundFile()).isSymLink() || !f.open(QIODevice::ReadOnly) ||
      f.size() > 4096) {
    *error = QStringLiteral("后台调度配置无法安全读取。");
    return {};
  }
  auto data = QJsonDocument::fromJson(f.readAll()).object();
  if (data["version"] != 1 || !data["enabled"].isDouble() ||
      (data["enabled"].toDouble() != 0 && data["enabled"].toDouble() != 1)) {
    *error = QStringLiteral("后台调度配置损坏。");
    return {};
  }
  return data;
}
bool setBackground(bool enabled, QString *error) {
  if (backgroundSettings(error).isEmpty())
    return false;
  QDir().mkpath(root());
  QSaveFile f(backgroundFile());
  f.setDirectWriteFallback(false);
  auto bytes =
      QJsonDocument(QJsonObject{{"version", 1}, {"enabled", enabled ? 1 : 0}})
          .toJson(QJsonDocument::Compact);
  if (!f.open(QIODevice::WriteOnly) ||
      !f.setPermissions(QFile::ReadOwner | QFile::WriteOwner) ||
      f.write(bytes) != bytes.size() || !f.commit()) {
    *error = QStringLiteral("后台调度配置保存失败。");
    return false;
  }
  return !enabled || startSupervisor(error);
}
int runSupervisor() {
  QDir().mkpath(root());
  QLockFile singleton(root() + "/automation-supervisor.lock");
  singleton.setStaleLockTime(0);
  if (!singleton.tryLock(0))
    return 0;
  QProcess child;
  QTimer poll;
  poll.setInterval(1000);
  bool handoff = false;
  qint64 retryAt = 0;
  int failures = 0;
  QString lastError;
  const auto tick = [&] {
    QString error;
    auto settings = backgroundSettings(&error);
    QLockFile intent(root() + "/automation-foreground.lock");
    intent.setStaleLockTime(0);
    const bool foreground = !intent.tryLock(0);
    if (!foreground)
      intent.unlock();
    bool enabled = error.isEmpty() && settings["enabled"].toInt() == 1;
    if (error != lastError && !error.isEmpty())
      qWarning().noquote() << QStringLiteral("后台监督配置异常：") << error;
    lastError = error;
    if (child.state() != QProcess::NotRunning) {
      if ((foreground || !enabled) && !handoff) {
        auto response = rpc("automations.background.handoff");
        handoff = response["ok"].toBool();
      }
      return;
    }
    handoff = false;
    if (!enabled) {
      QCoreApplication::quit();
      return;
    }
    if (foreground)
      return;
    // 只读探测项目锁；真正写入权仍由既有ProjectRepository原子获得。
    QLockFile project(root() + "/project-index.lock");
    project.setStaleLockTime(0);
    if (!project.tryLock(0))
      return;
    project.unlock();
    auto env = QProcessEnvironment::systemEnvironment();
    env.insert("QT_QPA_PLATFORM", "offscreen");
    child.setProcessEnvironment(env);
    child.setProcessChannelMode(QProcess::ForwardedChannels);
    if (QDateTime::currentMSecsSinceEpoch() < retryAt)
      return;
    child.start(program(), {"--automation-host"});
  };
  QObject::connect(&child, &QProcess::finished, QCoreApplication::instance(),
                   [&](int code, QProcess::ExitStatus status) {
                     if (code != 0 || status != QProcess::NormalExit) {
                       failures = qMin(failures + 1, 6);
                       retryAt = QDateTime::currentMSecsSinceEpoch() +
                                 (1 << failures) * 1000;
                       qWarning()
                           << QStringLiteral(
                                  "自动化后台宿主退出，等待后重试，退出码：")
                           << code;
                     } else {
                       failures = 0;
                       retryAt = 0;
                     }
                   });
  QObject::connect(&poll, &QTimer::timeout, QCoreApplication::instance(), tick);
  poll.start();
  QTimer::singleShot(0, QCoreApplication::instance(), tick);
  const int result = QCoreApplication::exec();
  if (child.state() != QProcess::NotRunning) {
    rpc("automations.background.handoff");
    child.waitForFinished(-1);
  }
  return result;
}
std::unique_ptr<QLockFile> foregroundLease(QString *error) {
  auto settings = backgroundSettings(error);
  if (settings.isEmpty())
    return {};
  if (settings["enabled"].toInt() != 1 &&
      !lockOwned(root() + "/automation-supervisor.lock"))
    return {};
  auto lease =
      std::make_unique<QLockFile>(root() + "/automation-foreground.lock");
  lease->setStaleLockTime(0);
  if (!lease->tryLock(2000))
    return {};
  // 前台保有意向期间，监督进程不会拉起新的后台宿主。已有回合先完成，再交回写入权。
  for (;;) {
    auto response = rpc("automations.background.status");
    if (response["ok"].toBool() &&
        response["result"].toObject()["role"].toInt() == 0)
      break;
    if (response["ok"].toBool()) {
      auto request = rpc("automations.background.handoff");
      if (!request["ok"].toBool()) {
        // 回合可能刚结束，端点在状态查询与交接请求之间关闭；继续等写锁，不能误报拒绝。
        const auto code = request["error"].toObject()["code"].toInt();
        if (code == -32601) {
          *error = QStringLiteral("后台版本不支持安全交接，请先正常停止后台。");
          return {};
        }
      }
    } else {
      // endpoint先销毁不等于项目写锁已释放，必须等旧仓库完成保存和析构。
      QLockFile project(root() + "/project-index.lock");
      project.setStaleLockTime(0);
      if (project.tryLock(0)) {
        project.unlock();
        break;
      }
    }
    QCoreApplication::processEvents();
    QThread::msleep(250);
  }
  return lease;
}
int backgroundCli(const QStringList &args) {
  QString error;
  auto action = args.value(0, "status");
  if (args.size() <= 1 &&
      (action == "--help" || action == "-h" || action == "help")) {
    std::puts(
        "用法：ex-agent-code automation-background "
        "start|stop|status\n后台默认关闭；stop等待活动回合结束，不强杀工具。");
    return 0;
  }
  bool ok = true;
  if (args.size() > 1) {
    ok = false;
    error = QStringLiteral("请只指定start、stop或status中的一个操作。");
  } else if (action == "start")
    ok = setBackground(true, &error);
  else if (action == "stop")
    ok = setBackground(false, &error);
  else if (action != "status") {
    ok = false;
    error = QStringLiteral("用法：automation-background start|stop|status");
  }
  auto settings = backgroundSettings(&error);
  const bool running = lockOwned(root() + "/automation-supervisor.lock");
  auto data = QJsonObject{
      {"ok", ok && error.isEmpty()},
      {"enabled", settings["enabled"]},
      {"supervisor", running ? 1 : 0},
      {"host", rpc("automations.background.status").value("result")},
      {"error", error}};
  std::puts(QJsonDocument(data).toJson(QJsonDocument::Compact).constData());
  return ok && error.isEmpty() ? 0 : 2;
}
} // namespace exagent::automation
