#include "provider.h"
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QUrlQuery>
namespace exagent::tasklinks::remote {
namespace {
class Jira final : public Provider {
public:
  Request request(Operation op, const Link &link,
                  const QVariantMap &p) const override {
    auto item = "/rest/api/3/issue/" + link.key;
    auto r = base(link, item);
    if (op == Discover) {
      auto url = r.network.url();
      url.setPath("/rest/api/3/search/jql");
      r.network.setUrl(url);
      auto term = p.value("query").toString();
      term.replace('\\', "\\\\");
      term.replace('"', "\\\"");
      QJsonObject body{
          {"maxResults", 30},
          {"fields", QJsonArray{"summary", "status", "updated"}},
          {"jql", term.isEmpty()
                      ? QString("ORDER BY updated DESC")
                      : "text ~ \"" + term + "\" ORDER BY updated DESC"}};
      if (!p.value("cursor").toString().isEmpty())
        body["nextPageToken"] = p.value("cursor").toString();
      jsonBody(r, body);
    } else if (op == Detail) {
      auto url = r.network.url();
      QUrlQuery q;
      q.addQueryItem("fields", "summary,description,status,updated");
      url.setQuery(q);
      r.network.setUrl(url);
    } else if (op == Workflow) {
      auto url = r.network.url();
      url.setPath(item + "/transitions");
      r.network.setUrl(url);
    } else if (op == Edit) {
      QJsonObject fields;
      if (p.contains("title"))
        fields["summary"] = p.value("title").toString();
      if (p.contains("description"))
        fields["description"] = adf(p.value("description").toString());
      jsonBody(r, {{"fields", fields}}, "PUT");
      r.mutation = true;
    } else if (op == Transition) {
      auto url = r.network.url();
      url.setPath(item + "/transitions");
      r.network.setUrl(url);
      jsonBody(r, {{"transition",
                    QJsonObject{{"id", p.value("stateId").toString()}}}});
      r.mutation = true;
    } else
      r.error = QStringLiteral("Jira不支持此操作。");
    if (r.mutation && r.network.rawHeader("Authorization").isEmpty())
      r.error = QStringLiteral(
          "请为此站点配置EX_JIRA_SITE、JIRA_EMAIL和JIRA_API_TOKEN。");
    return r;
  }
  QVariantMap decode(Operation op, const Link &link, const QJsonValue &value,
                     const QVariantMap &) const override {
    auto response = value.toObject();
    auto decodeIssue = [&](const QJsonObject &o) -> QVariantMap {
      auto actual = parse("https://" + QUrl(link.url).host() + "/browse/" +
                          o["key"].toString());
      if (actual.kind != JiraIssue)
        return {};
      auto f = o["fields"].toObject(), s = f["status"].toObject();
      auto result = issue(
          actual, f["summary"].toString(), adfText(f["description"]),
          f["updated"].toString(), s["id"].toString(), s["name"].toString(),
          s["statusCategory"].toObject()["key"] == "done" ? 2 : 1);
      result["structuredDescription"] = f["description"].isObject();
      result["descriptionHash"] = QString::fromLatin1(
          QCryptographicHash::hash(QJsonDocument(f["description"].toObject())
                                       .toJson(QJsonDocument::Compact),
                                   QCryptographicHash::Sha256)
              .toHex());
      return result;
    };
    if (op == Discover) {
      QVariantList items;
      for (const auto &entry : response["issues"].toArray()) {
        auto item = decodeIssue(entry.toObject());
        if (!item.isEmpty())
          items.append(item);
      }
      return {{"items", items},
              {"next", response["isLast"].toBool()
                           ? QString{}
                           : response["nextPageToken"].toString()}};
    }
    if (op == Detail) {
      auto result = decodeIssue(response);
      if (result.value("url").toString() != link.url)
        return {{"error", QStringLiteral("Jira响应不属于当前工单。")}};
      result["version"] = fingerprint(result);
      return result;
    }
    if (op == Workflow) {
      QVariantList items;
      for (auto v : response["transitions"].toArray()) {
        auto t = v.toObject();
        items.append(
            QVariantMap{{"id", t["id"].toString()},
                        {"label", t["name"].toString()},
                        {"targetState", t["to"].toObject()["id"].toString()},
                        {"requiresFields", t["hasScreen"].toBool()}});
      }
      return {{"workflow", items}};
    }
    return {};
  }
};
} // namespace
std::unique_ptr<Provider> jiraProvider() { return std::make_unique<Jira>(); }
} // namespace exagent::tasklinks::remote
