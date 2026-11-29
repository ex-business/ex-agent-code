#pragma once
#include "plugins/workbench_control/control_host.h"
namespace exagent::ssh {
class RemotePeer final : public QObject {
public:
  explicit RemotePeer(control::Host &);

private:
  QJsonObject execute(const QJsonObject &, QString *);
  bool save(const QJsonObject &, QString *);
  control::Host &m_host;
  QString m_path;
  QJsonObject m_data;
  bool m_valid = true;
};
} // namespace exagent::ssh
