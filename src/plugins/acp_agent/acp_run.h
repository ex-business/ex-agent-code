#pragma once
#include "agent/runtime_run.h"
#include "agent/cli/process_scope.h"
#include "agent/codex/thread_input.h"
#include <QJsonArray>
#include <QMap>
#include <QProcess>
#include <QTimer>
namespace exagent::acp {
class Run final : public agent::RuntimeRun {
  Q_OBJECT
public:
  Run(QJsonObject spec, QObject *parent);
  ~Run() override;
  void start() override;
  void interrupt() override;
  bool ownsSession(const QString &id) const override { return spec["conversationId"] == id; }
  bool decide(const QString &, bool) override;
private:
  enum Phase { Created=0, Initializing=1, Opening=2, Mode=3, Model=4, Prompting=5, Closing=6, Ended=7 };
  void read();
  void frame(const QJsonObject &);
  void response(const QJsonObject &);
  void update(const QJsonObject &);
  void permission(const QJsonObject &);
  void configureMode(const QJsonObject &);
  void configureModel();
  void prompt();
  void send(QJsonObject);
  void request(const QString &, QJsonObject);
  void publish(QJsonObject);
  void output(const QString &key, const QString &text, const QString &type, const QString &title, bool replace=false);
  void flush();
  void finish(int state, const QString &detail);
  void complete();
  QJsonObject spec, config, capabilities, sessionConfig;
  QProcess process;
  cli::ProcessScope scope;
  std::unique_ptr<codex::ThreadInputLock> lease, threadLease;
  QTimer timeout, coalesce, cleanup;
  QByteArray buffer;
  QString sessionId, connectionId, selectedMode, threadId;
  QMap<QString,QJsonObject> outputs;
  QHash<QString,QString> itemIds;
  QStringList outputOrder;
  QHash<QString,QJsonObject> toolSnapshots;
  struct Approval { QJsonValue id; QString allow, reject; };
  QHash<QString,Approval> approvals;
  QSet<QString> rpcIds;
  int serial=0, expected=0, phase=Created, finalState=5, frames=0;
  QString finalDetail;
  qsizetype bytes=0, snapshotBytes=0;
  bool stopping=false, resuming=false, thinking=false;
};
}
