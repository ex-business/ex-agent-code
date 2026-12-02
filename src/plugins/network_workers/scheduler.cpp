#include "network_service.h"
#include "plugins/lan_nodes/node_service.h"
#include <QDateTime>
#include <QUuid>
#include <algorithm>
namespace exagent::mesh {
void Service::acceptReply(const QString &key, const QJsonObject &reply,
                          const QString &error) {
  auto row = m_jobs.value(key);
  if (row.isEmpty())
    return;
  if (!error.isEmpty()) {
    row["state"] = Uncertain;
    row["detail"] = error;
    store("jobs", row);
    return;
  }
  if (reply["dispatch"] != row["envelope"].toObject()["dispatch"] ||
      reply["found"].toInt(-1) != 1 || !reply["state"].isDouble() ||
      reply["state"].toDouble() != reply["state"].toInt(-1) ||
      reply["state"].toInt() < 0 || reply["state"].toInt() > 5) {
    row["state"] = Uncertain;
    row["detail"] =
        QStringLiteral("远端未确认原派发，保持原目标且不重新执行。");
    store("jobs", row);
    return;
  }
  row["phase"] = Accepted;
  row["state"] = reply["state"];
  row.remove("detail");
  if (row["state"] == Completed || row["state"] == Failed) {
    if (!reply["result"].isString() ||
        reply["result"].toString().size() > 65536) {
      row["state"] = Uncertain;
      row["detail"] = QStringLiteral("远端结果格式或大小无效。");
    } else {
      row["result"] = reply["result"];
      row["truncated"] = reply["truncated"].toInt() == 1 ? 1 : 0;
    }
  }
  if (reply["acked"].toInt() == 1) {
    row["acked"] = 1;
    row["phase"] = Acknowledged;
  }
  store("jobs", row);
}
void Service::pumpJobs() {
  const auto now = QDateTime::currentMSecsSinceEpoch();
  auto keys = m_jobs.keys();
  std::sort(keys.begin(), keys.end());
  if (!keys.isEmpty())
    std::rotate(keys.begin(), keys.begin() + (m_jobCursor++ % keys.size()),
                keys.end());
  for (auto key : keys) {
    auto row = m_jobs.value(key);
    const auto state = row["state"].toInt();
    if (state == Decision && !row.contains("envelope"))
      continue;
    if (state == Completed || state == Failed) {
      if (row["delivered"].toInt() != 1) {
        if (!m_host.chat.agent()->publishNetworkResult(
                row["owner"].toString(),
                row["envelope"].toObject()["dispatch"].toString(),
                row["label"].toString(), row["result"].toString(), state))
          continue;
        row["delivered"] = 1;
        if (!store("jobs", row))
          continue;
      }
      if (row["acked"].toInt() == 1)
        continue;
    }
    auto envelope = row["envelope"].toObject();
    if (envelope.isEmpty()) {
      // 只对尚未发送的任务选择主机；发送后即使超时也不换目标重跑。
      bool chosen = false;
      for (auto v : m_config["hosts"].toArray()) {
        auto h = v.toObject();
        // 停用的LAN插件不参与新派发选址，不能先写Sent再因入口关闭变成Uncertain。
        if (h["transport"].toInt() == 2) {
          const auto nodes = qobject_cast<lan::Service *>(m_host.chat.lanNodes());
          if (!nodes || nodes->status()["enabled"].toInt() != 1) continue;
        }
        auto hostKey = h["id"].toString();
        if (!row["host"].toString().isEmpty() && row["host"] != hostKey)
          continue;
        if (m_seen.value(hostKey) < now - 15000)
          continue;
        for (auto w : m_capabilities.value(hostKey)["workers"].toArray()) {
          auto worker = w.toObject();
          if (worker["agent"] != row["agent"] || worker["ready"].toInt() != 1 ||
              !uuid(worker["id"].toString()))
            continue;
          bool labels = true;
          for (auto label : row["labels"].toArray())
            if (!worker["labels"].toArray().contains(label))
              labels = false;
          bool reserved = false;
          for (auto other : m_jobs)
            if (other["id"] != row["id"] && other["target"] == hostKey &&
                other["envelope"].toObject()["worker"] == worker["id"] &&
                other["state"] != Completed && other["state"] != Failed)
              reserved = true;
          if (!labels || reserved)
            continue;
          envelope = {
              {"version", 1},
              {"task", key},
              {"dispatch", QUuid::createUuid().toString(QUuid::WithoutBraces)},
              {"ownerHost", m_host.chat.agent()->workerHost()},
              {"ownerSession", row["owner"]},
              {"targetHost", h["instance"]},
              {"worker", worker["id"]},
              {"token", QUuid::createUuid().toString(QUuid::WithoutBraces)},
              {"agent", row["agent"]},
              {"text", row["text"]}};
          row["envelope"] = envelope;
          row["target"] = hostKey;
          row["label"] = worker["label"];
          row["phase"] = Prepared;
          row["state"] = Pending;
          if (!store("jobs", row))
            return;
          chosen = true;
          break;
        }
        if (chosen)
          break;
      }
      if (!chosen)
        continue;
      // 首次发送在下一轮统一处理；尚未获得通道的任务仍保留可发送状态。
      continue;
    }
    auto h = host(row["target"].toString());
    auto target = h["id"].toString();
    if (h.isEmpty() || m_retry.value(target) > now)
      continue;
    if (row["phase"].toInt() == Prepared) {
      if (m_busy.contains(target) || m_busy.size() >= 2)
        continue;
      row["phase"] = Sent;
      row["state"] = Uncertain;
      if (!store("jobs", row))
        continue;
      if (!call(h, "mesh.receive", {{"request", envelope}},
                [this, key](QJsonObject result, QString error) {
                  acceptReply(key, result, error);
                })) {
        row["phase"] = Prepared;
        row["state"] = Pending;
        store("jobs", row);
      }
      continue;
    }
    QJsonObject params{{"peer", envelope["ownerHost"]},
                       {"dispatch", envelope["dispatch"]},
                       {"token", envelope["token"]}};
    call(h, row["delivered"].toInt() == 1 ? "mesh.ack" : "mesh.status", params,
         [this, key](QJsonObject result, QString error) {
           acceptReply(key, result, error);
         });
  }
  // 空闲连接才刷新能力，结果回传和已发送任务对账优先。
  for (auto v : m_config["hosts"].toArray()) {
    auto h = v.toObject();
    auto key = h["id"].toString();
    if (!m_busy.contains(key) && m_retry.value(key) <= now &&
        m_seen.value(key) < now - 9000)
      probe(key);
  }
}
} // namespace exagent::mesh
