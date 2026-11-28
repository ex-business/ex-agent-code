#pragma once
#include <QHash>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
namespace exagent::plugins {
enum AcquisitionState {
  AcquireQueued = 0,
  AcquirePreparing = 1,
  AcquireRunning = 2,
  AcquireCompleted = 3,
  AcquireFailed = 4,
  AcquireUncertain = 5,
  AcquireCancelled = 6
};
class Manager;
class GitAcquisition;
class Acquisition final : public QObject {
  Q_OBJECT
public:
  explicit Acquisition(Manager &);
  ~Acquisition() override;
  QJsonObject install(const QString &action, const QString &directory,
                      const QJsonObject &manifest, QString *error);

private:
  QJsonObject execute(const QString &, const QJsonObject &, QString *);
  void browse(const QString &, const QJsonObject &);
  void record(QString id, int state, QJsonObject result = {},
              QString error = {});
  bool persist(QString *);
  Manager &m_manager;
  QString m_file, m_root;
  QJsonObject m_config;
  QNetworkAccessManager m_network;
  QHash<QString, QJsonObject> m_requests, m_indexes;
  QHash<QString, QPointer<GitAcquisition>> m_jobs;
  QHash<QString, QPointer<QNetworkReply>> m_replies;
  QSet<QString> m_installing, m_cancelled;
  bool m_valid = true;
};
} // namespace exagent::plugins
