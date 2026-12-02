#pragma once
#include "agent/runtime_run.h"
#include <QJsonArray>
#include <QMap>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QTimer>
namespace exagent::gateway {
class ChatRun final : public agent::RuntimeRun {
  Q_OBJECT
public:
  explicit ChatRun(QJsonObject spec, QObject *parent = nullptr);
  void start() override;
  void interrupt() override;
  bool ownsSession(const QString &id) const override {
    return m_spec["conversationId"] == id;
  }
  bool decide(const QString &, bool) override;

private:
  void send();
  void receive();
  void chunk(const QJsonObject &object);
  void nextTool();
  void publish(QJsonObject event);
  void flush();
  void finish(int state, const QString &detail);
  QJsonObject m_spec, m_usage;
  QJsonArray m_messages, m_pending;
  QMap<int, QJsonObject> m_calls;
  QNetworkAccessManager m_network;
  QPointer<QNetworkReply> m_reply;
  QTimer m_timeout, m_flush;
  QByteArray m_key, m_buffer;
  QString m_text, m_delta, m_token, m_item, m_reason, m_toolItem;
  int m_rounds = 0, m_tool = 0;
  qsizetype m_bytes = 0;
  bool m_done = false, m_complete = false;
};
} // namespace exagent::gateway
