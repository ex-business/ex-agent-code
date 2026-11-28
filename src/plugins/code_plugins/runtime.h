#pragma once
#include "worker_session.h"
#include <QHash>
#include <QJsonObject>
namespace exagent::plugins {
class Manager;
enum RequestState {
  Queued = 0,
  Starting = 1,
  Running = 2,
  Completed = 3,
  Failed = 4,
  Uncertain = 5,
  Cancelled = 6
};
class Runtime final : public QObject {
  Q_OBJECT
public:
  Runtime(Manager &, QObject *parent = nullptr);
  ~Runtime() override;
  QJsonObject submit(const QString &, const QString &, const QString &,
                     const QJsonObject &, QString *);
  QJsonObject request(const QString &, QString *);
  QJsonObject status() const;
  void stopPlugin(const QString &, const QString &reason);
signals:
  void requestChanged(QString id);

private:
  bool write(QJsonObject);
  void pump(const QString &);
  void settle(const QString &, QJsonObject, QString, bool);
  QJsonObject call(const QString &, const QString &, const QString &,
                   const QJsonObject &, QString *);
  Manager &m_manager;
  QString m_root;
  QHash<QString, QJsonObject> m_records;
  QHash<QString, QPointer<WorkerSession>> m_workers;
  QHash<QString, QStringList> m_queues;
  QHash<QString, QString> m_active;
  bool m_closing = false;
};
} // namespace exagent::plugins
