#include "deployment.h"
#include <QFileInfo>
#include <QSysInfo>
#include <QTimer>
#include <QUuid>
namespace exagent::ssh {
Deployment::Deployment(control::Host &host, Service &ssh)
    : QObject(&ssh), m_host(host), m_ssh(ssh) {
  for (const auto &action : {QStringLiteral("start"), QStringLiteral("status"),
                             QStringLiteral("stop")})
    host.add("ssh.deployment-" + action, {"workspace", "deployment"},
             [this, action](const QJsonObject &p, QString *e) {
               const auto workspace =
                   m_ssh.workspaceProfile(p["workspace"].toString());
               const auto profile = m_ssh.profile(workspace["host"].toString());
               if (profile.isEmpty() ||
                   QUuid(p["deployment"].toString()).isNull()) {
                 *e = QStringLiteral("远程工作区或部署标识无效。");
                 return QJsonObject{};
               }
               const auto request = m_ssh.callRemote(
                   profile,
                   {{"action", "deploy." + action},
                    {"path", workspace["path"]},
                    {"deployment", p["deployment"]}},
                   [](const QJsonObject &, QString &) {}, e);
               return request.isEmpty() ? QJsonObject{}
                                        : QJsonObject{{"request", request}};
             });
  host.add("ssh.deploy", {"workspace", "local"},
           [this](const QJsonObject &p, QString *e) { return start(p, e); });
  host.add("ssh.deployment", {"id"}, [this](const QJsonObject &p, QString *e) {
    if (!m_jobs.contains(p["id"].toString())) {
      *e = QStringLiteral("部署记录不存在或属于其他实例。");
      return QJsonObject{};
    }
    return m_jobs.value(p["id"].toString());
  });
}
QJsonObject Deployment::start(const QJsonObject &p, QString *error) {
  const auto workspace = m_ssh.workspaceProfile(p["workspace"].toString());
  const auto profile = m_ssh.profile(workspace["host"].toString());
  const auto local = p["local"].toString();
  if (profile.isEmpty() || workspace["state"].toInt() != 1 ||
      !QFileInfo(local).isAbsolute() || !QFileInfo(local).isFile() ||
      QFileInfo(local).isSymLink() || m_jobs.size() >= 64) {
    *error = QStringLiteral(
        "请选择已就绪工作区及本机EX可执行产物；最多保留64项部署记录。");
    return {};
  }
  const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
  const auto system =
      QSysInfo::kernelType() == "darwin"  ? QStringLiteral("Darwin")
      : QSysInfo::kernelType() == "linux" ? QStringLiteral("Linux")
                                          : QSysInfo::kernelType();
  const auto machine = QSysInfo::currentCpuArchitecture();
  m_jobs[id] = {
      {"id", id}, {"state", 0}, {"phase", 1}, {"workspace", p["workspace"]}};
  const auto request = m_ssh.callRemote(
      profile,
      {{"action", "deploy.prepare"},
       {"path", workspace["path"]},
       {"deployment", id},
       {"system", system},
       {"machine", machine}},
      [this, id, profile, workspace, local](const QJsonObject &prepared,
                                            QString &error) {
        if (!error.isEmpty()) {
          m_jobs[id]["state"] = 3;
          m_jobs[id]["error"] = error;
          return;
        }
        QString failure;
        const auto transfer = m_host.invoke("ssh.transfer",
                                            {{"workspace", workspace["id"]},
                                             {"file", prepared["file"]},
                                             {"local", local},
                                             {"direction", 1}},
                                            &failure);
        if (!failure.isEmpty()) {
          m_jobs[id]["state"] = 3;
          m_jobs[id]["error"] = failure;
          return;
        }
        m_jobs[id]["phase"] = 2;
        m_jobs[id]["transfer"] = transfer["id"];
        auto *poll = new QTimer(this);
        poll->setInterval(300);
        connect(
            poll, &QTimer::timeout, this, [this, id, profile, workspace, poll] {
              QString failure;
              const auto transfer =
                  m_host.invoke("ssh.transfer-request",
                                {{"id", m_jobs[id]["transfer"]}}, &failure);
              if (failure.isEmpty() && transfer["state"] == 0)
                return;
              poll->stop();
              poll->deleteLater();
              if (!failure.isEmpty() || transfer["state"] != 2) {
                m_jobs[id]["state"] = 3;
                m_jobs[id]["error"] =
                    failure.isEmpty() ? transfer["error"] : QJsonValue(failure);
                return;
              }
              m_jobs[id]["phase"] = 3;
              QString error;
              const auto request = m_ssh.callRemote(
                  profile,
                  {{"action", "deploy.verify"},
                   {"path", workspace["path"]},
                   {"deployment", id},
                   {"sha256", transfer["result"].toObject()["sha256"]}},
                  [this, id](const QJsonObject &result, QString &error) {
                    // 只确认新版本安装与依赖，不替换活动进程或已有配对；失败保留版本目录。
                    m_jobs[id]["state"] = error.isEmpty() ? 2 : 3;
                    m_jobs[id]["error"] = error;
                    m_jobs[id]["result"] = result;
                  },
                  &error);
              if (request.isEmpty()) {
                m_jobs[id]["state"] = 3;
                m_jobs[id]["error"] = error;
              }
            });
        poll->start();
      },
      error);
  if (request.isEmpty()) {
    m_jobs.remove(id);
    return {};
  }
  return {{"id", id}, {"state", 0}};
}
} // namespace exagent::ssh
