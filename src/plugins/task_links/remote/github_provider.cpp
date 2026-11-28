#include "provider.h"
#include <QRegularExpression>
#include <QUrlQuery>
namespace exagent::tasklinks::remote {
namespace {
QString repository(const Link &l) {
  return QUrl(l.url).path().section('/', 1, 2);
}
QString prefix(const Link &l) { return "/repos/" + repository(l); }
class Github final : public Provider {
public:
  Request request(Operation op, const Link &link,
                  const QVariantMap &p) const override {
    auto root = prefix(link);
    auto item =
        root + (link.kind == PullRequest ? "/pulls/" : "/issues/") + link.key;
    Request r = base(link, item);
    if (op == Discover) {
      auto term = p.value("query").toString();
      term.replace('\\', "\\\\");
      term.replace('"', "\\\"");
      auto url = r.network.url();
      url.setPath("/search/issues");
      QUrlQuery q;
      q.addQueryItem("q",
                     "repo:" + repository(link) + " " +
                         (p.value("pulls").toBool() ? "is:pr " : "is:issue ") +
                         (term.isEmpty() ? QString{} : "\"" + term + "\""));
      q.addQueryItem("sort", "updated");
      q.addQueryItem("order", "desc");
      q.addQueryItem("per_page", "30");
      int page = p.value("cursor", "1").toString().toInt();
      if (page < 1 || page > 34) {
        r.error = QStringLiteral("GitHub分页超出1000条搜索限制。");
        return r;
      }
      q.addQueryItem("page", QString::number(page));
      url.setQuery(q);
      r.network.setUrl(url);
    } else if (op == Files || op == Reviews || op == Checks) {
      auto url = r.network.url();
      if (op == Checks) {
        const auto sha = p.value("headSha").toString();
        if (!QRegularExpression("^[0-9a-f]{40,64}$").match(sha).hasMatch()) {
          r.error = QStringLiteral("PR提交版本无效。");
          return r;
        }
        url.setPath(root + "/commits/" + sha + "/check-runs");
      } else
        url.setPath(item + (op == Files ? "/files" : "/reviews"));
      QUrlQuery q;
      q.addQueryItem("per_page", "30");
      int page = p.value("cursor", "1").toString().toInt();
      if (page < 1 || page > 100) {
        r.error = QStringLiteral("PR分页参数无效。");
        return r;
      }
      q.addQueryItem("page", QString::number(page));
      url.setQuery(q);
      r.network.setUrl(url);
    } else if (op == Edit) {
      QJsonObject fields;
      if (p.contains("title"))
        fields["title"] = p.value("title").toString();
      if (p.contains("description"))
        fields["body"] = p.value("description").toString();
      jsonBody(r, fields, "PATCH");
      r.mutation = true;
    } else if (op == Transition) {
      auto state = p.value("stateId").toString();
      if (state != "open" && state != "closed") {
        r.error = QStringLiteral("GitHub状态无效。");
        return r;
      }
      jsonBody(r, {{"state", state}}, "PATCH");
      r.mutation = true;
    } else if (op == SubmitReview) {
      auto event = p.value("event").toInt();
      if (link.kind != PullRequest || event < 1 || event > 3) {
        r.error = QStringLiteral("PR审查动作无效。");
        return r;
      }
      auto url = r.network.url();
      url.setPath(item + "/reviews");
      r.network.setUrl(url);
      jsonBody(r, {{"event", event == 1   ? "COMMENT"
                             : event == 2 ? "APPROVE"
                                          : "REQUEST_CHANGES"},
                   {"body", p.value("body").toString()},
                   {"commit_id", p.value("headSha").toString()},
                   {"comments", QJsonArray::fromVariantList(
                                    p.value("comments").toList())}});
      r.mutation = true;
    } else if (op != Detail && op != Workflow)
      r.error = QStringLiteral("GitHub操作暂不支持。");
    if (r.mutation && r.network.rawHeader("Authorization").isEmpty())
      r.error = QStringLiteral("远端写入需要配置GH_TOKEN。");
    return r;
  }
  QVariantMap decode(Operation op, const Link &link, const QJsonValue &v,
                     const QVariantMap &p) const override {
    auto o = v.toObject();
    if (op == Detail) {
      auto actual = parse(o["html_url"].toString());
      if (actual.url != link.url)
        return {{"error", QStringLiteral("GitHub响应不属于当前任务。")}};
      bool merged = o["merged"].toBool();
      auto result = issue(link, o["title"].toString(), o["body"].toString(),
                          o["updated_at"].toString(), o["state"].toString(),
                          merged ? "merged" : o["state"].toString(),
                          merged                   ? 3
                          : o["state"] == "closed" ? 2
                          : o["draft"].toBool()    ? 4
                                                   : 1);
      if (link.kind == PullRequest) {
        result["headSha"] = o["head"].toObject()["sha"].toString();
        result["baseSha"] = o["base"].toObject()["sha"].toString();
        result["baseRef"] = o["base"].toObject()["ref"].toString();
        result["headRef"] = o["head"].toObject()["ref"].toString();
        result["changedFiles"] = o["changed_files"].toInt();
      }
      result["workflow"] =
          merged ? QVariantList{}
                 : QVariantList{QVariantMap{{"id", "open"},
                                            {"label", QStringLiteral("打开")}},
                                QVariantMap{{"id", "closed"},
                                            {"label", QStringLiteral("关闭")}}};
      result["version"] = fingerprint(result);
      return result;
    }
    if (op == Discover) {
      QVariantList items;
      for (auto entry : o["items"].toArray()) {
        auto item = entry.toObject();
        auto l = parse(item["html_url"].toString());
        if (l.kind == Invalid || repository(l) != repository(link))
          continue;
        items.append(issue(l, item["title"].toString(), {},
                           item["updated_at"].toString(),
                           item["state"].toString(), item["state"].toString(),
                           item["state"] == "closed" ? 2 : 1));
      }
      int page = p.value("cursor", "1").toString().toInt();
      return {{"items", items},
              {"next", page * 30 < qMin(1000, o["total_count"].toInt())
                           ? QString::number(page + 1)
                           : QString{}},
              {"limited", o["incomplete_results"].toBool() ||
                              o["total_count"].toInt() > 1000}};
    }
    if (op == Files || op == Reviews || op == Checks) {
      auto entries = op == Checks ? o["check_runs"].toArray() : v.toArray();
      QVariantList items;
      for (const auto &entry : entries) {
        auto e = entry.toObject();
        if (op == Files)
          items.append(
              QVariantMap{{"path", e["filename"].toString()},
                          {"previousPath", e["previous_filename"].toString()},
                          {"statusLabel", e["status"].toString()},
                          {"patch", e["patch"].toString().left(262144)},
                          {"truncated", e["patch"].toString().size() > 262144},
                          {"additions", e["additions"].toInt()},
                          {"deletions", e["deletions"].toInt()}});
        else if (op == Reviews)
          items.append(
              QVariantMap{{"id", QString::number(e["id"].toInteger())},
                          {"author", e["user"].toObject()["login"].toString()},
                          {"statusLabel", e["state"].toString()},
                          {"body", e["body"].toString().left(65536)},
                          {"commit", e["commit_id"].toString()}});
        else
          items.append(QVariantMap{
              {"name", e["name"].toString()},
              {"statusLabel",
               e["status"].toString() + " / " + e["conclusion"].toString()},
              {"summary",
               e["output"].toObject()["summary"].toString().left(65536)}});
      }
      int page = p.value("cursor", "1").toString().toInt();
      return {{"items", items},
              {"next", entries.size() == 30 && page < 100
                           ? QString::number(page + 1)
                           : QString{}}};
    }
    if (op == SubmitReview) {
      if (o["commit_id"].toString() != p.value("headSha").toString() ||
          o["id"].toInteger() <= 0)
        return {{"error", QStringLiteral("审查响应无法确认，请勿重复提交。")}};
      return {{"id", QString::number(o["id"].toInteger())},
              {"statusLabel", o["state"].toString()}};
    }
    return {};
  }
};
} // namespace
std::unique_ptr<Provider> githubProvider() {
  return std::make_unique<Github>();
}
} // namespace exagent::tasklinks::remote
