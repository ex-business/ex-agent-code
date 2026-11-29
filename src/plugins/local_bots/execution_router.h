#pragma once
#include "plugins/workbench_control/control_host.h"
namespace exagent::bots {
class ExecutionRouter {
public:
  explicit ExecutionRouter(control::Host &host) : m_host(host) {}
  bool busy(const QJsonObject &bot) const;
  bool validate(const QString &agent, const QString &host,
                QString *error) const;
  QJsonObject send(const QJsonObject &bot, const QString &text,
                   QString *error) const;

private:
  control::Host &m_host;
};
} // namespace exagent::bots
