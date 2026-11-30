#pragma once
#include "ssh_service.h"
namespace exagent::ssh {
class Deployment final : public QObject {
public:
  Deployment(control::Host &, Service &);

private:
  QJsonObject start(const QJsonObject &, QString *);
  control::Host &m_host;
  Service &m_ssh;
  QHash<QString, QJsonObject> m_jobs;
};
} // namespace exagent::ssh
