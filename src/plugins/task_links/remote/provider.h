#pragma once
#include "../task_provider.h"
#include <QJsonArray>
#include <QVariantMap>
#include <memory>
namespace exagent::tasklinks::remote {
enum Operation {
  Discover = 1,
  Detail = 2,
  Workflow = 3,
  Edit = 4,
  Transition = 5,
  Files = 6,
  Reviews = 7,
  Checks = 8,
  SubmitReview = 9,
  MergePull = 10,
  WorkflowRuns = 11,
  RerunWorkflow = 12,
  WorkflowDetail = 13,
  ReviewThreads = 14,
  ResolveThread = 15,
  ThreadDetail = 16
};
struct Request {
  QNetworkRequest network;
  QByteArray method = "GET", body;
  QString error;
  bool mutation = false;
};
class Provider {
public:
  virtual ~Provider() = default;
  virtual Request request(Operation, const Link &,
                          const QVariantMap &) const = 0;
  virtual QVariantMap decode(Operation, const Link &, const QJsonValue &,
                             const QVariantMap &) const = 0;
};
std::unique_ptr<Provider> githubProvider();
std::unique_ptr<Provider> linearProvider();
std::unique_ptr<Provider> jiraProvider();
std::unique_ptr<Provider> provider(Kind);
Link scope(Kind, const QString &);
QString fingerprint(const QVariantMap &);
Request base(const Link &, const QString &path);
void jsonBody(Request &, const QJsonObject &,
              const QByteArray &method = "POST");
QString adfText(const QJsonValue &, int depth = 0);
QJsonObject adf(const QString &);
QVariantMap issue(const Link &, const QString &title, const QString &body,
                  const QString &updated, const QString &remoteState,
                  const QString &status, int state);
} // namespace exagent::tasklinks::remote
