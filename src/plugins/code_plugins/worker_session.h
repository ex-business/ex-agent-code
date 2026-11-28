#pragma once
#include "infrastructure/ipc/rpc_channel.h"
#include <QLocalServer>
#include <QPointer>
#include <QProcess>
#include <QTimer>
#include <functional>
namespace exagent::plugins {
class WorkerSession final : public QObject {
  Q_OBJECT
public:
  using HostCall = std::function<QJsonObject(const QString &,
                                             const QJsonObject &, QString *)>;
  WorkerSession(QJsonObject manifest, HostCall, QObject *parent = nullptr);
  ~WorkerSession() override;
  bool invoke(const QString &job, const QString &command,
              const QJsonObject &params);
  void stop();
  bool ready() const { return m_ready && !m_stopped; }
  qint64 pid() const { return m_process.processId(); }
signals:
  void initialized();
  void completed(QString job, QJsonObject result, QString error,
                 bool effectPossible);
  void failed(QString error);

private:
  void connected();
  void fail(QString error);
  void monitor();
  void start();
  QJsonObject m_manifest;
  HostCall m_hostCall;
  QLocalServer m_server;
  QProcess m_process;
  QPointer<ipc::RpcChannel> m_channel;
  QTimer m_deadline, m_budget, m_idle;
  QString m_secret, m_startRequest, m_callRequest, m_job;
  bool m_ready = false, m_stopped = false, m_effect = false;
  int m_capCalls = 0, m_connections = 0, m_unknownBudget = 0;
};
quint64 workerMemory(qint64 pid);
} // namespace exagent::plugins
