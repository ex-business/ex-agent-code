#pragma once
#include "infrastructure/ipc/rpc_channel.h"
#include <QHash>
#include <QJSEngine>
#include <QJSValue>
#include <QObject>
#include <QSet>
namespace exagent::plugins {
class ScriptBridge final : public QObject {
  Q_OBJECT
public:
  ScriptBridge(QJSEngine &, ipc::RpcChannel &, QObject *parent = nullptr);
  Q_INVOKABLE void add(const QString &, const QJSValue &);
  Q_INVOKABLE void call(const QString &, const QString &, const QString &);
  Q_INVOKABLE void finish(const QString &, bool, const QString &);
  void request(const QString &, const QString &, const QJsonObject &);
  void reply(const QString &, bool, const QJsonObject &);

private:
  QJSEngine &m_engine;
  ipc::RpcChannel &m_channel;
  QJSValue m_api;
  QHash<QString, QJSValue> m_handlers;
  QSet<QString> m_commands;
  QHash<QString, QString> m_calls;
  QString m_job, m_request;
  int m_budget = 0;
  bool m_initialized = false;
};
int runPluginWorker(int argc, char **argv);
} // namespace exagent::plugins
