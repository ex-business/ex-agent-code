#include "task_remote.h"
#include "plugins/diff_review/patch_lines.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonDocument>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QUuid>
#include <QtConcurrent>
namespace exagent {
using namespace tasklinks;
using namespace tasklinks::remote;
TaskRemote::TaskRemote(QObject *parent) : QObject(parent) {}
TaskRemote::~TaskRemote() {
  // 值成员先于QObject销毁；取消过的旧reply也不能在此期间回调已释放状态。
  for (auto reply : m_network.findChildren<QNetworkReply *>()) {
    disconnect(reply, nullptr, this, nullptr);
    reply->abort();
  }
}
QString TaskRemote::ledgerKey() const {
  return "task-remote/pending/" +
         QString::fromLatin1(
             QCryptographicHash::hash(m_link.url.toUtf8(),
                                      QCryptographicHash::Sha256)
                 .toHex());
}
bool TaskRemote::acquireLock() {
  const auto directory =
      QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) +
      "/task-remote-locks";
  if (QFileInfo(directory).isSymLink() || !QDir().mkpath(directory) ||
      !QFile::setPermissions(directory, QFile::ReadOwner | QFile::WriteOwner |
                                            QFile::ExeOwner))
    return false;
  auto lock = std::make_unique<QLockFile>(
      directory + '/' + ledgerKey().section('/', -1) + ".lock");
  lock->setStaleLockTime(0);
  if (!lock->tryLock(0))
    return false;
  m_lock = std::move(lock);
  return true;
}
bool TaskRemote::ledger(int outcome) {
  if (m_pending.isEmpty() || !m_lock)
    return false;
  QSettings s;
  s.sync();
  const auto previous = s.value(ledgerKey()).toMap();
  // 锁内核对动作归属，不能让另一窗口的成功结果覆盖未确认的写入。
  if (outcome == Pending) {
    if (!previous.isEmpty() && previous.value("outcome").toInt() == Pending)
      return false;
  } else if (previous.value("actionId").toString() != m_actionId)
    return false;
  auto record = m_pending;
  record["actionId"] = m_actionId;
  record["outcome"] = outcome;
  record["url"] = m_link.url;
  record["at"] = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
  s.setValue(ledgerKey(), record);
  s.sync();
  if (s.status() != QSettings::NoError)
    return false;
  qInfo().noquote() << QStringLiteral("远端动作记录已保存 actionId=%1 kind=%2 "
                                      "task=%3 operation=%4 outcome=%5")
                           .arg(m_actionId)
                           .arg(int(m_link.kind))
                           .arg(m_link.key)
                           .arg(m_pending.value("operation").toInt())
                           .arg(outcome);
  return true;
}
void TaskRemote::fail(QString message, bool unknown) {
  m_lock.reset();
  m_error = std::move(message);
  m_uncertain = m_uncertain || unknown;
  m_state = unknown ? Uncertain : Failed;
  emit changed();
}
void TaskRemote::cancel() {
  if (writing())
    return;
  ++m_generation;
  if (m_reply) {
    auto r = m_reply;
    m_reply.clear();
    r->abort();
  }
  m_state = Idle;
  emit changed();
}
void TaskRemote::exchange(Operation op, const Link &link, QVariantMap args,
                          Result done) {
  auto adapter = provider(link.kind);
  if (!adapter) {
    done({{"error", QStringLiteral("任务提供者不可用。")}});
    return;
  }
  const auto request = adapter->request(op, link, args);
  if (!request.error.isEmpty()) {
    done({{"error", request.error}, {"rejected", request.mutation}});
    return;
  }
  auto *reply = m_network.sendCustomRequest(request.network, request.method,
                                            request.body);
  m_reply = reply;
  const auto generation = ++m_generation;
  constexpr int limit = 8 * 1024 * 1024;
  reply->setReadBufferSize(limit + 1);
  connect(reply, &QIODevice::readyRead, reply, [reply] {
    if (reply->bytesAvailable() > limit)
      reply->abort();
  });
  QTimer::singleShot(15000, reply, [reply] {
    if (!reply->isFinished())
      reply->abort();
  });
  connect(
      reply, &QNetworkReply::finished, this,
      [this, reply, generation, link, args, op, mutation = request.mutation,
       done = std::move(done)]() mutable {
        reply->deleteLater();
        if (generation != m_generation || m_reply != reply)
          return;
        m_reply.clear();
        const int http =
            reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() != QNetworkReply::NoError || http < 200 ||
            http >= 300 || reply->bytesAvailable() > limit) {
          bool unknown = mutation && (http == 0 || http >= 500 || http == 408);
          QString error =
              http == 401 || http == 403
                  ? QStringLiteral(
                        "访问被拒绝，请检查当前平台的凭据、权限或限额。")
              : http == 409 || http == 412
                  ? QStringLiteral("远端版本冲突，请刷新后重新审阅。")
              : http == 429
                  ? QStringLiteral("平台限流，请稍后手动重试。")
                  : QStringLiteral("远端请求失败（HTTP %1），未自动重试。")
                        .arg(http);
          if (reply->bytesAvailable() > limit)
            error = QStringLiteral("远端响应超过8 MiB预算，已停止读取。");
          if (unknown)
            error = QStringLiteral(
                "远端写入结果未确认，请先到平台核对，禁止直接重试。");
          done({{"error", error},
                {"uncertain", unknown},
                {"rejected",
                 mutation && http >= 400 && http < 500 && http != 408}});
          return;
        }
        const auto bytes = reply->readAll();
        auto watcher = new QFutureWatcher<QVariantMap>(this);
        connect(watcher, &QFutureWatcher<QVariantMap>::finished, this,
                [this, watcher, generation, done = std::move(done)]() mutable {
                  watcher->deleteLater();
                  if (generation != m_generation)
                    return;
                  done(watcher->result());
                });
        // 只把有界的不可变响应交给后台解析，界面线程不解析大型补丁或描述。
        watcher->setFuture(QtConcurrent::run([bytes, link, args, op, mutation] {
          QJsonParseError parse;
          auto json = bytes.isEmpty() ? QJsonDocument()
                                      : QJsonDocument::fromJson(bytes, &parse);
          if (!bytes.isEmpty() && parse.error != QJsonParseError::NoError)
            return QVariantMap{
                {"error", QStringLiteral("远端响应不是有效JSON。")},
                {"uncertain", mutation}};
          auto adapter = provider(link.kind);
          auto result =
              adapter->decode(op, link,
                              json.isArray() ? QJsonValue(json.array())
                                             : QJsonValue(json.object()),
                              args);
          if (mutation && result.contains("error"))
            result["uncertain"] = true;
          QVariantList sizes;
          for (const auto &row : result.value("items").toList())
            sizes.append(QJsonDocument::fromVariant(row)
                             .toJson(QJsonDocument::Compact)
                             .size());
          result["itemBytes"] = sizes;
          return result;
        }));
      });
}
void TaskRemote::discover(int kind, const QString &scopeUrl,
                          const QString &query, bool pulls, bool more) {
  if (writing())
    return;
  if (query.size() > 512) {
    fail(QStringLiteral("搜索文字超过512字符。"));
    return;
  }
  auto target = tasklinks::remote::scope(Kind(kind), scopeUrl);
  if (target.kind == Invalid) {
    fail(QStringLiteral("请输入GitHub仓库、Linear组织或Jira站点的HTTPS地址。"));
    return;
  }
  QVariantMap search{{"query", query}, {"pulls", pulls}, {"scope", target.url}};
  if (more && (search != m_search || m_next.isEmpty()))
    return;
  cancel();
  m_scope = target;
  if (!more) {
    m_rows.clear();
    m_rowsBytes = 0;
    m_next.clear();
    m_search = search;
  }
  m_state = Reading;
  m_error.clear();
  auto args = search;
  args["cursor"] = m_next.isEmpty() ? "1" : m_next;
  if (kind != GithubIssue && m_next.isEmpty())
    args["cursor"] = "";
  exchange(Discover, target, args, [this, more](QVariantMap result) {
    if (result.contains("error")) {
      fail(result.value("error").toString());
      return;
    }
    auto rows = result.value("items").toList();
    if (!more) {
      m_rows.clear();
      m_rowsBytes = 0;
    }
    QSet<QString> seen;
    for (const auto &v : m_rows)
      seen.insert(v.toMap().value("url").toString());
    const auto sizes = result.value("itemBytes").toList();
    int index = 0;
    bool limited = false;
    for (const auto &v : rows) {
      auto row = v.toMap();
      auto cost = sizes.value(index++).toLongLong();
      auto url = row.value("url").toString();
      if (seen.contains(url))
        continue;
      if (m_rows.size() >= 1000 || m_rowsBytes + cost > 16 * 1024 * 1024) {
        limited = true;
        break;
      }
      m_rows.append(row);
      m_rowsBytes += cost;
      seen.insert(url);
    }
    m_next = result.value("next").toString().left(4096);
    if (limited || m_rows.size() >= 1000) {
      m_next.clear();
      result["limited"] = true;
    }
    m_notice = result.value("limited").toBool()
                   ? QStringLiteral("已达到平台搜索预算，部分结果未显示。")
                   : QString{};
    m_state = Ready;
    emit changed();
  });
  emit changed();
}
void TaskRemote::detail(Result done) {
  auto link = m_link;
  exchange(
      Detail, link, {},
      [this, link, done = std::move(done)](QVariantMap result) mutable {
        if (result.contains("error")) {
          done(result);
          return;
        }
        if (result.value("version").toString().size() != 64 ||
            result.value("updated").toString().isEmpty() ||
            result.value("remoteStateId").toString().isEmpty()) {
          done({{"error",
                 QStringLiteral(
                     "平台返回的任务版本或状态字段不完整，未启用编辑。")}});
          return;
        }
        if (link.kind == JiraIssue) {
          exchange(
              Workflow, link, {},
              [result, done = std::move(done)](QVariantMap workflow) mutable {
                if (workflow.contains("error")) {
                  result["workflow"] = QVariantList{};
                  result["workflowError"] = workflow.value("error");
                } else
                  result["workflow"] = workflow.value("workflow");
                done(result);
              });
        } else
          done(result);
      });
}
void TaskRemote::inspect(const QString &url) {
  if (writing())
    return;
  auto target = parse(url);
  if (target.kind == Invalid) {
    fail(QStringLiteral("任务链接无效。"));
    return;
  }
  cancel();
  m_link = target;
  m_item.clear();
  m_files.clear();
  m_rows.clear();
  m_rowsBytes = 0;
  m_next.clear();
  m_section = 0;
  QSettings settings;
  m_pending = settings.value(ledgerKey()).toMap();
  m_uncertain =
      !m_pending.isEmpty() && m_pending.value("outcome").toInt() == Pending;
  refresh();
}
void TaskRemote::refresh() {
  if (writing() || m_link.kind == Invalid)
    return;
  cancel();
  m_state = Reading;
  m_error.clear();
  detail([this](QVariantMap result) {
    if (result.contains("error")) {
      fail(result.value("error").toString());
      return;
    }
    if (m_item.value("version") != result.value("version"))
      m_files.clear();
    m_item = result;
    m_state = Ready;
    m_notice =
        m_uncertain
            ? QStringLiteral("有一次远端写入尚未确认，请到平台核对后再继续。")
            : QString{};
    emit changed();
  });
  emit changed();
}
void TaskRemote::loadSection(int section, bool more) {
  if (writing() || m_link.kind != PullRequest || section < Files ||
      (section > Checks && section!=WorkflowRuns && section!=ReviewThreads) || m_item.value("headSha").toString().isEmpty())
    return;
  if (more && (m_section != section || m_next.isEmpty()))
    return;
  cancel();
  m_section = section;
  if (!more) {
    m_rows.clear();
    m_rowsBytes = 0;
    m_next.clear();
  }
  m_state = Reading;
  m_error.clear();
  auto expected = m_item.value("version").toString();
  auto args = m_item;
  args["cursor"] = m_next.isEmpty() ? "1" : m_next;
  exchange(Operation(section), m_link, args,
           [this, expected, more](QVariantMap result) {
             if (result.contains("error")) {
               fail(result.value("error").toString());
               return;
             }
             if (m_item.value("version") != expected) {
               fail(QStringLiteral("PR版本已变化，请刷新审查。"));
               return;
             }
             detail([this, expected, more, result](QVariantMap current) {
               if (current.contains("error") ||
                   current.value("version") != expected) {
                 m_files.clear();
                 fail(QStringLiteral(
                     "加载期间PR版本发生变化或无法核对，未发布差异。"));
                 return;
               }
               if (!more) {
                 m_rows.clear();
                 m_rowsBytes = 0;
               }
               qsizetype bytes = m_rowsBytes;
               bool limited = false;
               int rowIndex = 0;
               const auto sizes = result.value("itemBytes").toList();
               for (const auto &row : result.value("items").toList()) {
                 bytes += sizes.value(rowIndex++).toLongLong();
                 if (bytes > 16 * 1024 * 1024 || m_rows.size() >= 1000) {
                   limited = true;
                   break;
                 }
                 m_rows.append(row);
                 m_rowsBytes = bytes;
               }
               m_next = limited ? QString{} : result.value("next").toString();
               if (m_section == Files)
                 m_files = m_rows;
               m_notice =
                   limited ? QStringLiteral(
                                 "已达到审查列表预算，请在平台查看其余内容。")
                           : result.value("limited").toBool() ? QStringLiteral("已达到平台分页上限，列表可能不完整，请在平台继续查看。") : QString{};
               m_state = Ready;
               emit changed();
             });
           });
  emit changed();
}
bool TaskRemote::edit(const QString &version, const QString &title,
                      const QString &description, bool replaceStructured) {
  if (busy() || uncertain() || m_item.value("version") != version ||
      title.trimmed().isEmpty() || title.size() > 512 ||
      description.size() > 65536)
    return false;
  QVariantMap changes;
  if (title != m_item.value("title"))
    changes["title"] = title;
  if (description != m_item.value("description")) {
    if (m_item.value("descriptionTruncated").toBool()) {
      fail(QStringLiteral("描述超过编辑预算，请在平台页面编辑完整内容。"));
      return false;
    }
    if (m_item.value("structuredDescription").toBool() && !replaceStructured) {
      fail(
          QStringLiteral("修改Jira富文本描述前需要确认将其替换为纯文本段落。"));
      return false;
    }
    changes["description"] = description;
  }
  if (changes.isEmpty())
    return false;
  write(Edit, changes);
  return writing();
}
bool TaskRemote::transition(const QString &version, const QString &stateId) {
  if (busy() || uncertain() || m_item.value("version") != version)
    return false;
  for (auto v : m_item.value("workflow").toList()) {
    auto option = v.toMap();
    if (option.value("id") != stateId)
      continue;
    if (option.value("requiresFields").toBool()) {
      fail(QStringLiteral("此Jira转换需要额外表单，请在工单页面完成。"));
      return false;
    }
    write(Transition, {{"stateId", stateId},
                       {"targetState", option.value("targetState", stateId)}});
    return writing();
  }
  return false;
}
bool TaskRemote::submitReview(const QString &version, int event,
                              const QString &body,
                              const QVariantList &comments) {
  if (busy() || uncertain() || m_link.kind != PullRequest ||
      m_item.value("version") != version ||
      m_item.value("state").toInt() != 1 || event < 1 || event > 3 ||
      body.size() > 65536 || comments.size() > 100 ||
      ((event == 1 || event == 3) && body.trimmed().isEmpty() &&
       comments.isEmpty()))
    return false;
  // 行批注必须来自当前提交已加载的完整补丁；旧提交、缺失补丁和截断补丁不允许盲投。
  QHash<QString, review::PatchLines> files;
  for (const auto &v : m_files) {
    auto f = v.toMap();
    if (f.value("truncated").toBool())
      continue;
    files.insert(f.value("path").toString(),
                 review::parsePatch(f.value("patch").toString().split('\n')));
  }
  QVariantList sanitized;
  for (const auto &v : comments) {
    auto c = v.toMap();
    const auto path = c.value("path").toString();
    const auto side = c.value("side").toString();
    const auto line = c.value("line").toInt();
    if (!files.contains(path) || (side != "LEFT" && side != "RIGHT") ||
        line < 1 || c.value("body").toString().trimmed().isEmpty() ||
        c.value("body").toString().size() > 1500)
      return false;
    bool found = false;
    for (auto pair : files[path].rows)
      if ((side == "LEFT" ? pair.first : pair.second) == line) {
        found = true;
        break;
      }
    if (!found)
      return false;
    sanitized.append(QVariantMap{{"path", path},
                                 {"line", line},
                                 {"side", side},
                                 {"body", c.value("body").toString()}});
  }
  write(SubmitReview, {{"event", event},
                       {"body", body},
                       {"comments", sanitized},
                       {"headSha", m_item.value("headSha")}});
  return writing();
}
bool TaskRemote::resolveThread(const QString &version,const QString &threadId,bool resolved){
 if(busy() || uncertain() || m_section!=ReviewThreads || m_item.value("version")!=version)return false;
 bool found=false;for(const auto &entry:m_rows)if(entry.toMap().value("id").toString()==threadId)found=true;if(!found)return false;
 auto args=m_item;args["threadId"]=threadId;args["resolved"]=resolved;m_state=Reading;emit changed();
 exchange(ThreadDetail,m_link,args,[this,version,args,resolved](QVariantMap thread){
  if(thread.contains("error") || thread.value("resolved").toBool()==resolved || !thread.value(resolved?"canResolve":"canUnresolve").toBool() || m_item.value("version")!=version){fail(QStringLiteral("线程权限、状态或PR版本已变化。"));return;}
  write(ResolveThread,{{"threadId",args.value("threadId")},{"resolved",resolved}});
 });return true;
}
bool TaskRemote::rerunWorkflow(const QString &version,const QString &runId){
 if(busy() || uncertain() || m_section!=WorkflowRuns || m_item.value("version")!=version)return false;
 bool found=false;for(const auto &entry:m_rows)if(entry.toMap().value("id").toString()==runId)found=true;
 if(!found)return false;
 auto args=m_item;args["runId"]=runId;m_state=Reading;emit changed();
 exchange(WorkflowDetail,m_link,args,[this,version,args](QVariantMap run){
   if(run.contains("error") || !run.value("canRerun").toBool() || m_item.value("version")!=version){fail(QStringLiteral("工作流状态或版本已变化，请重新加载。"));return;}
   write(RerunWorkflow,{{"runId",args.value("runId")},{"headSha",args.value("headSha")}});
 });return true;
}
bool TaskRemote::mergePull(const QString &version,int method){
  if(busy() || uncertain() || m_link.kind!=PullRequest || m_item.value("version")!=version || m_item.value("state").toInt()!=1 || method<1 || method>3)return false;
  // 合并必须绑定已审阅的head；沿用跨进程锁、预检和未决账本，失败不自动重放。
  write(MergePull,{{"headSha",m_item.value("headSha")},{"mergeMethod",method}});return writing();
}
void TaskRemote::write(Operation op, QVariantMap parameters) {
  const auto expected = m_item.value("version").toString();
  if (expected.isEmpty())
    return;
  if (!acquireLock()) {
    fail(QStringLiteral("另一窗口或进程正在修改此任务，请等待其完成。"));
    return;
  }
  QSettings latestSettings;
  latestSettings.sync();
  auto pending = latestSettings.value(ledgerKey()).toMap();
  if (!pending.isEmpty() && pending.value("outcome").toInt() == Pending) {
    m_pending = pending;
    fail(QStringLiteral("此任务存在未确认的远端动作，请先人工核对。"), true);
    return;
  }
  m_actionId = QUuid::createUuid().toString(QUuid::WithoutBraces);
  m_state = Preflight;
  m_error.clear();
  m_notice.clear();
  detail([this, op, parameters, expected](QVariantMap latest) mutable {
    if (latest.contains("error")) {
      fail(latest.value("error").toString());
      return;
    }
    if (latest.value("version") != expected) {
      m_item = latest;
      fail(QStringLiteral("远端内容或PR提交已变化，未执行写入；请重新审阅。"));
      return;
    }
    auto args = parameters;
    args["resourceId"] = latest.value("resourceId");
    if (op == Transition) {
      bool allowed = false;
      for (auto v : latest.value("workflow").toList())
        if (v.toMap().value("id") == parameters.value("stateId") &&
            !v.toMap().value("requiresFields").toBool())
          allowed = true;
      if (!allowed) {
        fail(QStringLiteral("此状态转换已不再可用。"));
        return;
      }
    }
    // 请求发出前持久记录未决动作；超时或退出后不自动重放任何远端写入。
    m_pending = {
        {"operation", int(op)}, {"parameters", args}, {"version", expected}};
    m_pending["actionId"] = m_actionId;
    if (!ledger(Pending)) {
      fail(QStringLiteral("未决动作无法持久保存，未发送远端写入。"));
      return;
    }
    m_state = Writing;
    emit changed();
    exchange(op, m_link, args, [this, op, args](QVariantMap result) {
      if (result.contains("error")) {
        if (result.value("rejected").toBool())
          ledger(Rejected);
        fail(result.value("error").toString(),
             !result.value("rejected").toBool());
        return;
      }
      if (op == SubmitReview || op==RerunWorkflow || op==ResolveThread) {
        if (!ledger(Confirmed)) {
          fail(QStringLiteral(
                   "远端结果已确认，但动作账本无法保存，请先人工核对。"),
               true);
          return;
        }
        m_lock.reset();
        m_uncertain = false;
        m_state = Ready;
        m_notice =
            op==ResolveThread ? QStringLiteral("线程状态已确认，请刷新列表。") : op==RerunWorkflow ? QStringLiteral("平台已接受重跑请求，请刷新工作流查看执行结果。") : QStringLiteral("审查已提交：") + result.value("id").toString();
        emit mutationConfirmed(op);
        emit changed();
        return;
      }
      m_state = Verifying;
      emit changed();
      detail([this, op, args](QVariantMap verified) {
        if (verified.contains("error")) {
          fail(QStringLiteral("请求已发送，但无法读回结果，请先到平台核对。"),
               true);
          return;
        }
        m_item = verified;
        bool confirmed = true;
        for (const auto &key : {"title", "description"})
          if (args.contains(key) && args.value(key) != verified.value(key))
            confirmed = false;
        if(op==MergePull && verified.value("state").toInt()!=3)confirmed=false;
        if (op == Transition && args.value("targetState").toString() !=
                                    verified.value("remoteStateId").toString())
          confirmed = false;
        if (!confirmed) {
          fail(QStringLiteral(
                   "远端读回结果与本次修改不一致，请先核对，不要直接重试。"),
               true);
          return;
        }
        if (!ledger(Confirmed)) {
          fail(QStringLiteral(
                   "远端结果已确认，但动作账本无法保存，请先人工核对。"),
               true);
          return;
        }
        m_lock.reset();
        m_uncertain = false;
        m_state = Ready;
        m_notice = QStringLiteral("远端修改已读回确认。");
        emit mutationConfirmed(op);
        emit changed();
      });
    });
  });
  emit changed();
}
void TaskRemote::acknowledgeUncertain() {
  if (busy() || !m_uncertain)
    return;
  if (!acquireLock()) {
    fail(QStringLiteral("另一窗口正在修改此任务，暂不能解除未决保护。"), true);
    return;
  }
  QSettings s;
  s.sync();
  const auto latest = s.value(ledgerKey()).toMap();
  if (latest.value("actionId") != m_pending.value("actionId")) {
    fail(QStringLiteral("未决动作已变化，请重新打开任务核对。"), true);
    return;
  }
  m_actionId = latest.value("actionId").toString();
  if (!ledger(Acknowledged)) {
    fail(QStringLiteral("人工核对结果无法保存，仍保留写入保护。"), true);
    return;
  }
  m_lock.reset();
  m_uncertain = false;
  m_error.clear();
  m_notice = QStringLiteral("已记录人工核对，后续写入仍会重新检查远端版本。");
  m_state = Ready;
  emit changed();
}
} // namespace exagent
