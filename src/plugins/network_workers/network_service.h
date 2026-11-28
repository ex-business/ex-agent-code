#pragma once
#include "journal.h"
#include "plugins/workbench_control/control_host.h"
#include "protocol.h"
#include "ssh_transport.h"
#include <QFutureWatcher>
#include <QHash>
#include <QTimer>
namespace exagent::mesh {
class Service final : public QObject {
  Q_OBJECT
  Q_PROPERTY(bool ready READ ready NOTIFY changed)
  Q_PROPERTY(QString error READ error NOTIFY changed)
  Q_PROPERTY(QVariantList hosts READ hosts NOTIFY changed)
  Q_PROPERTY(QVariantList workers READ workers NOTIFY changed)
  Q_PROPERTY(QVariantList jobs READ jobs NOTIFY changed)
  Q_PROPERTY(QVariantList receipts READ receipts NOTIFY changed)
public:
  explicit Service(control::Host &);
  ~Service() override;
  bool ready() const { return m_ready; }
  QString error() const { return m_error; }
  QVariantList hosts() const;
  QVariantList workers() const;
  QVariantList jobs() const;
  QVariantList receipts() const;
  Q_INVOKABLE QVariantMap operate(const QString &,
                                  const QVariantMap &params = {});
  Q_INVOKABLE bool projectBusy(const QString &) const;
  Q_INVOKABLE bool workspaceBusy(const QString &) const;
signals:
  void changed();

private:
  QJsonObject execute(const QString &, const QJsonObject &, QString *);
  QJsonObject capabilities(const QString &, QString *) const;
  QJsonObject receive(const QJsonObject &, QString *);
  QJsonObject status(const QJsonObject &, QString *);
  QJsonObject acknowledge(const QJsonObject &, QString *);
  void pump();
  void pumpReceipts();
  void pumpJobs();
  void probe(const QString &);
  bool store(const QString &, QJsonObject);
  bool configure(QJsonObject, QString *);
  QJsonObject host(const QString &) const;
  QJsonObject publication(const QString &) const;
  bool call(const QJsonObject &, const QString &, const QJsonObject &,
            Transport::Callback);
  void acceptReply(const QString &, const QJsonObject &, const QString &);
  void notify(QString);
  void requestRecord(QString, int, QJsonObject = {}, QString = {});
  control::Host &m_host;
  Journal m_journal;
  std::unique_ptr<Transport> m_transport;
  QJsonObject m_config;
  QHash<QString, QJsonObject> m_jobs, m_receipts, m_capabilities, m_requests;
  QHash<QString, qint64> m_seen, m_retry;
  QSet<QString> m_busy;
  QFutureWatcher<QJsonObject> m_loader;
  QTimer m_timer;
  int m_jobCursor = 0;
  bool m_ready = false, m_closing = false;
  QString m_error;
};
} // namespace exagent::mesh
