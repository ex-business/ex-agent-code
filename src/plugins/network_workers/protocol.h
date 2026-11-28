#pragma once
#include <QJsonObject>
namespace exagent::mesh {
enum State {
  Pending = 0,
  Decision = 1,
  Working = 2,
  Completed = 3,
  Failed = 4,
  Uncertain = 5
};
enum Delivery { Prepared = 0, Sent = 1, Accepted = 2, Acknowledged = 3 };
bool uuid(const QString &);
bool agentKind(const QString &);
bool validRequest(const QJsonObject &, QString *error);
QString digest(const QJsonObject &);
QJsonObject publicJob(QJsonObject);
} // namespace exagent::mesh
