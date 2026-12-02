#pragma once
#include <QHostAddress>
#include <QJsonObject>
namespace exagent::lan {
enum ConnectionState : int { Pending = 0, Active = 1, Revoked = 2 };
enum Direction : int { Incoming = 1, Outgoing = 2 };
enum HostState : int { Stopped = 0, Starting = 1, Hosting = 2, HostFailed = 3 };
bool uuid(const QString &);
bool localAddress(const QHostAddress &);
bool endpoint(const QString &);
QString secret();
QString hash(const QString &);
bool sameSecret(const QString &, const QString &);
QJsonObject publicPeer(QJsonObject);
} // namespace exagent::lan
