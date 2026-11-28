#include "provider.h"
namespace exagent::tasklinks::remote {
namespace {
class Linear final : public Provider {
public:
  Request request(Operation op, const Link &link,
                  const QVariantMap &p) const override {
    auto r = base(link, "/graphql");
    QString query;
    QJsonObject variables;
    if (op == Discover) {
      query =
          "query "
          "Discover($after:String,$filter:IssueFilter){issues(first:30,after:$"
          "after,filter:$filter){nodes{identifier url title updatedAt state{id "
          "name type}} pageInfo{hasNextPage endCursor}}}";
      variables = {{"after", p.value("cursor").toString().isEmpty()
                                 ? QJsonValue()
                                 : QJsonValue(p.value("cursor").toString())}};
      auto term = p.value("query").toString();
      if (!term.isEmpty())
        variables["filter"] = QJsonObject{
            {"or",
             QJsonArray{
                 QJsonObject{
                     {"title", QJsonObject{{"containsIgnoreCase", term}}}},
                 QJsonObject{{"description",
                              QJsonObject{{"containsIgnoreCase", term}}}}}}};
    } else if (op == Detail || op == Workflow) {
      query = "query Detail($id:String!){issue(id:$id){id identifier url "
              "title description updatedAt state{id name type} "
              "team{states(first:100){nodes{id name type}}}}}";
      variables = {{"id", link.key}};
    } else if (op == Edit || op == Transition) {
      query = "mutation "
              "Update($id:String!,$input:IssueUpdateInput!){issueUpdate(id:$"
              "id,input:$input){success issue{id url updatedAt}}}";
      QJsonObject input;
      if (op == Transition)
        input["stateId"] = p.value("stateId").toString();
      else {
        if (p.contains("title"))
          input["title"] = p.value("title").toString();
        if (p.contains("description"))
          input["description"] = p.value("description").toString();
      }
      variables = {{"id", p.value("resourceId").toString()}, {"input", input}};
      r.mutation = true;
    } else {
      r.error = QStringLiteral("Linear不支持此操作。");
      return r;
    }
    jsonBody(r, {{"query", query}, {"variables", variables}});
    return r;
  }
  QVariantMap decode(Operation op, const Link &link, const QJsonValue &value,
                     const QVariantMap &) const override {
    auto response = value.toObject();
    if (response.contains("errors"))
      return {{"error",
               QStringLiteral("Linear拒绝请求，请检查凭据、权限或字段约束。")}};
    auto data = response["data"].toObject();
    auto decodeIssue = [&](const QJsonObject &o) -> QVariantMap {
      auto actual = parse(o["url"].toString());
      if (actual.kind != LinearIssue ||
          QUrl(actual.url).path().section('/', 1, 1) !=
              QUrl(link.url).path().section('/', 1, 1))
        return {};
      auto state = o["state"].toObject();
      auto type = state["type"].toString();
      return issue(actual, o["title"].toString(), o["description"].toString(),
                   o["updatedAt"].toString(), state["id"].toString(),
                   state["name"].toString(),
                   type == "completed" || type == "canceled" ? 2 : 1);
    };
    if (op == Discover) {
      auto collection = data["issues"].toObject();
      QVariantList items;
      for (const auto &entry : collection["nodes"].toArray()) {
        auto item = decodeIssue(entry.toObject());
        if (!item.isEmpty())
          items.append(item);
      }
      auto page = collection["pageInfo"].toObject();
      return {{"items", items},
              {"next", page["hasNextPage"].toBool()
                           ? page["endCursor"].toString()
                           : QString{}}};
    }
    if (op == Detail || op == Workflow) {
      auto o = data["issue"].toObject();
      auto result = decodeIssue(o);
      if (result.value("url").toString() != link.url ||
          o["id"].toString().isEmpty())
        return {{"error", QStringLiteral("Linear响应不属于当前组织和工单。")}};
      result["resourceId"] = o["id"].toString();
      QVariantList workflow;
      for (auto v :
           o["team"].toObject()["states"].toObject()["nodes"].toArray()) {
        auto state = v.toObject();
        workflow.append(QVariantMap{{"id", state["id"].toString()},
                                    {"label", state["name"].toString()}});
      }
      result["workflow"] = workflow;
      result["version"] = fingerprint(result);
      return result;
    }
    if ((op == Edit || op == Transition) &&
        !data["issueUpdate"].toObject()["success"].toBool())
      return {{"error", QStringLiteral("Linear未确认修改成功，请刷新核对。")}};
    return {};
  }
};
} // namespace
std::unique_ptr<Provider> linearProvider() {
  return std::make_unique<Linear>();
}
} // namespace exagent::tasklinks::remote
