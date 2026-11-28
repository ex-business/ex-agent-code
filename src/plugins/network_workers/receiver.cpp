#include "network_service.h"
namespace exagent::mesh {
QJsonObject Service::capabilities(const QString &peer, QString *error) const {
  if (!uuid(peer)) {
    *error = QStringLiteral("监督实例标识无效。");
    return {};
  }
  QJsonArray workers;
  for (auto value : m_config["workers"].toArray()) {
    auto pub = value.toObject();
    if (pub["peer"] != peer || pub["enabled"].toInt() != 1)
      continue;
    auto descriptor =
        m_host.chat.agent()->networkWorkerDescriptor(pub["session"].toString());
    if (descriptor.isEmpty() ||
        descriptor["fingerprint"] != pub["fingerprint"].toVariant())
      continue;
    bool reserved = false;
    for (auto r : m_receipts)
      if (r["worker"] == pub["id"] && r["state"] != Completed &&
          r["state"] != Failed)
        reserved = true;
    workers.append(QJsonObject{
        {"id", pub["id"]},
        {"agent", pub["agent"]},
        {"label", pub["label"]},
        {"labels", pub["labels"]},
        {"ready", descriptor["ready"].toInt() == 1 && !reserved ? 1 : 0}});
  }
  return {{"version", 1},
          {"host", m_host.chat.agent()->workerHost()},
          {"workers", workers}};
}
QJsonObject Service::receive(const QJsonObject &request, QString *error) {
  if (!validRequest(request, error))
    return {};
  if (m_host.chat.previewMode() ||
      request["targetHost"] != m_host.chat.agent()->workerHost()) {
    *error = QStringLiteral("接收实例不匹配或处于只读预览。");
    return {};
  }
  const auto dispatch = request["dispatch"].toString();
  auto prior = m_journal.get("receipts", dispatch);
  // 先检查持久收据，包括已归档收据；相同派发永远不产生第二次执行。
  if (!prior.isEmpty()) {
    if (prior.contains("storageError") || prior["envelope"] != request) {
      *error = QStringLiteral("派发标识已存在且内容不一致或日志不可读。");
      return {};
    }
    return status({{"peer", request["ownerHost"]},
                   {"dispatch", dispatch},
                   {"token", request["token"]}},
                  error);
  }
  auto pub = publication(request["worker"].toString());
  auto descriptor =
      m_host.chat.agent()->networkWorkerDescriptor(pub["session"].toString());
  if (pub["enabled"].toInt() != 1 || pub["peer"] != request["ownerHost"] ||
      pub["agent"] != request["agent"] || descriptor.isEmpty() ||
      descriptor["fingerprint"] != pub["fingerprint"].toVariant()) {
    *error =
        QStringLiteral("Worker未发布给此监督实例，或工作区及权限配置已变化。");
    return {};
  }
  QJsonObject row{{"version", 1},
                  {"id", dispatch},
                  {"worker", pub["id"]},
                  {"envelope", request},
                  {"state", pub["automatic"].toInt() == 1 ? Pending : Decision},
                  {"acked", 0}};
  if (!store("receipts", row)) {
    *error = m_error;
    return {};
  }
  QTimer::singleShot(0, this, &Service::pump);
  return status({{"peer", request["ownerHost"]},
                 {"dispatch", dispatch},
                 {"token", request["token"]}},
                error);
}
QJsonObject Service::status(const QJsonObject &p, QString *error) {
  auto row = m_journal.get("receipts", p["dispatch"].toString());
  auto envelope = row["envelope"].toObject();
  if (!uuid(p["peer"].toString()) || !uuid(p["token"].toString()) ||
      row.contains("storageError") ||
      (!row.isEmpty() && (envelope["ownerHost"] != p["peer"] ||
                          envelope["token"] != p["token"]))) {
    *error = QStringLiteral("协作收据不存在或无权读取。");
    return {};
  }
  QJsonObject result{{"version", 1},
                     {"host", m_host.chat.agent()->workerHost()},
                     {"found", row.isEmpty() ? 0 : 1},
                     {"dispatch", p["dispatch"]}};
  if (!row.isEmpty())
    for (auto key :
         {"state", "run", "result", "truncated", "acked", "waitingApproval"})
      if (row.contains(key))
        result[key] = row[key];
  return result;
}
QJsonObject Service::acknowledge(const QJsonObject &p, QString *error) {
  auto result = status(p, error);
  if (!error->isEmpty() || result["found"].toInt() != 1)
    return result;
  auto row = m_journal.get("receipts", p["dispatch"].toString());
  if (row["state"] != Completed && row["state"] != Failed) {
    *error = QStringLiteral("任务尚未结束，不能确认回传。");
    return {};
  }
  if (row["acked"].toInt() != 1) {
    row["acked"] = 1;
    if (!store("receipts", row)) {
      *error = m_error;
      return {};
    }
  }
  return status(p, error);
}
void Service::pumpReceipts() {
  for (auto key : m_receipts.keys()) {
    auto row = m_receipts.value(key);
    int state = row["state"].toInt();
    auto pub = publication(row["worker"].toString());
    auto session = pub["session"].toString();
    if ((state == Working || state == Uncertain) &&
        !row["run"].toString().isEmpty()) {
      auto report = m_host.chat.agent()->networkWorkerReport(
          session, row["run"].toString());
      if (!report.isEmpty()) {
        for (auto i = report.cbegin(); i != report.cend(); ++i)
          row[i.key()] = QJsonValue::fromVariant(i.value());
        store("receipts", row);
      }
      continue;
    }
    if (state != Pending)
      continue;
    auto descriptor = m_host.chat.agent()->networkWorkerDescriptor(session);
    if (pub["enabled"].toInt() != 1 || descriptor.isEmpty() ||
        descriptor["fingerprint"] != pub["fingerprint"].toVariant()) {
      row["state"] = Failed;
      row["result"] =
          QStringLiteral("Worker绑定已撤销或配置变化，任务未执行。");
      store("receipts", row);
      continue;
    }
    bool reserved = false;
    for (auto other : m_receipts)
      if (other["id"] != row["id"] &&
          publication(other["worker"].toString())["session"] == session &&
          (other["state"] == Working || other["state"] == Uncertain))
        reserved = true;
    if (reserved || descriptor["ready"].toInt() != 1)
      continue;
    // 外部执行前先落盘不确定状态；崩溃发生在交接间隙时不自动重放副作用。
    row["state"] = Uncertain;
    if (!store("receipts", row))
      continue;
    auto run = m_host.chat.agent()->submitIndependent(
        session, row["envelope"].toObject()["text"].toString());
    if (run.isEmpty()) {
      row["state"] = Failed;
      row["result"] = QStringLiteral(
          "Agent未接受任务，请检查接收端工作区、权限及输入租约。");
    } else {
      row["run"] = run;
      row["state"] = Working;
    }
    store("receipts", row);
  }
}
} // namespace exagent::mesh
