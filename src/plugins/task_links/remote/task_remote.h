#pragma once
#include "provider.h"
#include <QLockFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QtQml/qqmlregistration.h>
#include <functional>
namespace exagent {
class TaskRemote : public QObject {
  Q_OBJECT
  QML_NAMED_ELEMENT(TaskRemote)
  Q_PROPERTY(int state READ state NOTIFY changed)
  Q_PROPERTY(bool busy READ busy NOTIFY changed)
  Q_PROPERTY(bool writing READ writing NOTIFY changed)
  Q_PROPERTY(bool uncertain READ uncertain NOTIFY changed)
  Q_PROPERTY(QString error READ error NOTIFY changed)
  Q_PROPERTY(QString notice READ notice NOTIFY changed)
  Q_PROPERTY(QVariantList rows READ rows NOTIFY changed)
  Q_PROPERTY(QString next READ next NOTIFY changed)
  Q_PROPERTY(QVariantMap item READ item NOTIFY changed)
  Q_PROPERTY(int section READ section NOTIFY changed)
public:
  enum State {
    Idle = 0,
    Reading = 1,
    Preflight = 2,
    Writing = 3,
    Verifying = 4,
    Failed = 5,
    Uncertain = 6,
    Ready = 7
  };
  Q_ENUM(State)
  explicit TaskRemote(QObject *parent = nullptr);
  ~TaskRemote() override;
  int state() const { return m_state; }
  bool busy() const { return m_state == Reading || writing(); }
  bool writing() const {
    return m_state == Preflight || m_state == Writing || m_state == Verifying;
  }
  bool uncertain() const { return m_uncertain; }
  QString error() const { return m_error; }
  QString notice() const { return m_notice; }
  QVariantList rows() const { return m_rows; }
  QString next() const { return m_next; }
  QVariantMap item() const { return m_item; }
  int section() const { return m_section; }
  Q_INVOKABLE void discover(int provider, const QString &scope,
                            const QString &query, bool pulls = false,
                            bool more = false);
  Q_INVOKABLE void inspect(const QString &url);
  Q_INVOKABLE void refresh();
  Q_INVOKABLE void loadSection(int section, bool more = false);
  Q_INVOKABLE bool edit(const QString &version, const QString &title,
                        const QString &description,
                        bool replaceStructured = false);
  Q_INVOKABLE bool transition(const QString &version, const QString &stateId);
  Q_INVOKABLE bool submitReview(const QString &version, int event,
                                const QString &body,
                                const QVariantList &comments);
  Q_INVOKABLE bool resolveThread(const QString &version,const QString &threadId,bool resolved);
  Q_INVOKABLE bool rerunWorkflow(const QString &version,const QString &runId);
  Q_INVOKABLE bool mergePull(const QString &version,int method);
  Q_INVOKABLE void cancel();
  Q_INVOKABLE void acknowledgeUncertain();
signals:
  void changed();
  void mutationConfirmed(int operation);

private:
  enum Outcome { Pending = 0, Confirmed = 1, Rejected = 2, Acknowledged = 3 };
  using Result = std::function<void(QVariantMap)>;
  void exchange(tasklinks::remote::Operation, const tasklinks::Link &,
                QVariantMap, Result);
  void detail(Result);
  void fail(QString, bool uncertain = false);
  void write(tasklinks::remote::Operation, QVariantMap);
  bool ledger(int outcome);
  bool acquireLock();
  std::unique_ptr<QLockFile> m_lock;
  QString m_actionId;
  QString ledgerKey() const;
  QNetworkAccessManager m_network;
  QPointer<QNetworkReply> m_reply;
  tasklinks::Link m_link, m_scope;
  QVariantMap m_item, m_search, m_pending;
  QVariantList m_rows, m_files;
  qsizetype m_rowsBytes = 0;
  QString m_error, m_notice, m_next;
  int m_state = Idle, m_section = 0;
  quint64 m_generation = 0;
  bool m_uncertain = false;
};
} // namespace exagent
