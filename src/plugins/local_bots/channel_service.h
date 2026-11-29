#pragma once
#include "plugins/mobile_gateway/http_server.h"
#include "plugins/workbench_control/control_host.h"
#include <QNetworkAccessManager>
#include <QTimer>
namespace exagent::bots {
enum InboxState {
  Waiting = 0,
  Dispatching = 1,
  Executing = 2,
  Finished = 3,
  Rejected = 4,
  Unknown = 5
};
enum DeliveryState {
  Awaiting = 0,
  Delivering = 1,
  Delivered = 2,
  Retry = 3,
  Stopped = 4
};
class Channels final : public QObject {
  Q_OBJECT
public:
  explicit Channels(control::Host &);
  ~Channels() override;

private:
  QJsonObject execute(const QString &, const QJsonObject &, QString *);
  mobile::Response receive(const mobile::Request &);
  void pump();
  bool write(const QString &, const QJsonObject &);
  QJsonObject read(const QString &) const;
  QByteArray key(const QJsonObject &) const;
  void deliver(QJsonObject);
  control::Host &m_host;
  QString m_root;
  QJsonObject m_config;
  QHash<QString, QJsonObject> m_events;
  QSet<QString> m_sending;
  mobile::HttpServer m_server;
  QNetworkAccessManager m_network;
  QTimer m_timer;
  int m_cursor = 0;
  bool m_valid = true;
};
} // namespace exagent::bots
