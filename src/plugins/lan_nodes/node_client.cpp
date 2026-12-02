#include "domain/ipc/protocol.h"
#include "node_protocol.h"
#include "node_service.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QUrl>
namespace exagent::lan {
void Service::ensureHttp() {
    if (m_http) return;
    ServiceLaunch launch;
    launch.arguments = {QStringLiteral("--lan-http-worker")};
    launch.producerId = QStringLiteral("lan-http");
    launch.requiredCapabilities = {QStringLiteral("system.ping"), QStringLiteral("stream.resume"), QStringLiteral("lan.request")};
    m_http = std::make_unique<LocalServiceProcess>(launch, nullptr);
    connect(m_http.get(), &LocalServiceProcess::ready, this, &Service::drainHttp);
    connect(m_http.get(), &LocalServiceProcess::failure, this, &Service::failHttp);
    connect(m_http.get(), &LocalServiceProcess::response, this, [this](QString id, QJsonValue value) {
        auto done = m_callbacks.take(id);
        if (!done || m_closing) return;
        --m_requests;
        const auto result = value.toObject();
        done(result["result"].toObject(), result["error"].toString());
    });
    connect(m_http.get(), &LocalServiceProcess::requestFailed, this, [this](QString id, int, QString error) {
        auto done = m_callbacks.take(id);
        if (!done || m_closing) return;
        --m_requests;
        done({}, error);
    });
}
void Service::failHttp(const QString &error) {
    if (m_closing) return;
    // 子进程失败只退回本次请求；消息仍在私有存储，下轮沿用原ID，禁止重放新任务。
    auto callbacks = std::move(m_callbacks);
    auto waiting = std::move(m_waiting);
    m_callbacks.clear(); m_waiting.clear(); m_requests = 0;
    for (auto &done : callbacks) done({}, error);
    for (auto &item : waiting) item.done({}, error);
}
void Service::drainHttp() {
    if (m_closing || !m_http || m_http->state() != ipc::ServiceState::Ready) return;
    auto waiting = std::move(m_waiting);
    m_waiting.clear();
    for (auto &item : waiting) {
        const auto id = m_http->request("lan.request", item.params);
        if (id.isEmpty()) { --m_requests; item.done({}, QStringLiteral("节点后台请求队列不可用。")); }
        else m_callbacks.insert(id, std::move(item.done));
    }
}
void Service::request(const QJsonObject &peer, const QString &path, const QJsonObject &body, Callback done) {
    if (m_closing || !m_enabled || m_requests >= 4 || !endpoint(peer["origin"].toString()) ||
        QJsonDocument(body).toJson(QJsonDocument::Compact).size() > 65536) {
        done({}, QStringLiteral("节点请求忙、地址无效或超过容量。")); return;
    }
    ensureHttp();
    ++m_requests;
    // 配对凭据仅通过已认证的本机RPC传递，不进入子进程参数或日志。
    m_waiting.append({{{"origin", peer["origin"]}, {"token", peer["token"]},
                       {"pin", peer["pin"]}, {"path", path}, {"body", body}}, std::move(done)});
    m_http->start();
    drainHttp();
}
void Service::call(const QString &connection, const QString &method, const QJsonObject &params,
                   Callback done) {
    const auto row = peer(connection);
    if (row["direction"] != Outgoing || row["state"] != Active) {
        done({}, QStringLiteral("局域网协作连接未获批准或已撤销。"));
        return;
    }
    request(row, "rpc",
            {{"connection", connection}, {"node", m_node}, {"method", method}, {"params", params}},
            std::move(done));
}
void Service::pump() {
    if (m_closing || !m_enabled || !m_store.ready() || !m_host.chat.projects()->writable() || m_host.chat.previewMode())
        return;
    if (m_http && !m_waiting.isEmpty()) m_http->start();
    const auto rows = m_data["peers"].toArray();
    int inspected = 0;
    // 连接槽有限时轮询游标必须前进，不能让数组头部节点永久占用所有心跳机会。
    while (!rows.isEmpty() && inspected++ < rows.size() && m_requests < 3) {
        m_peerCursor %= rows.size();
        const auto row = rows[m_peerCursor].toObject();
        m_peerCursor = (m_peerCursor + 1) % rows.size();
        if (row["direction"] == Outgoing && row["state"] != Revoked)
            syncPeer(row);
    }
    emit changed();
}
void Service::syncPeer(const QJsonObject &row) {
    const auto id = row["id"].toString();
    if (m_busy.contains(id) || m_requests >= 3)
        return;
    m_busy.insert(id);
    QJsonArray acks;
    const auto messages = m_data["messages"].toArray();
    for (auto v : messages) {
        const auto m = v.toObject();
        if (m["peer"] == id && m["direction"] == Incoming) {
            acks.append(m["id"]);
            if (acks.size() > 32)
                acks.removeFirst();
        }
    }
    int outgoing = 0;
    for (auto v : m_data["peers"].toArray()) {
        const auto p = v.toObject();
        if (p["direction"] == Outgoing && p["state"] != Revoked)
            ++outgoing;
    }
    const auto interval = qMax(3000, ((outgoing + 2) / 3) * 3000);
    m_grace[id] = interval * 2 + 8000;
    request(
        row, "poll", {{"connection", id}, {"node", m_node}, {"acks", acks}, {"intervalMs", interval}},
        [this, id, node = row["node"]](QJsonObject reply, QString error) {
            m_busy.remove(id);
            if (!error.isEmpty()) {
                m_peerErrors[id] = error;
                emit changed();
                return;
            }
            m_peerErrors.remove(id);
            if (reply["node"] != node || reply["connection"] != id || !ipc::integer(reply["state"], 0, 2) ||
                !reply["messages"].isArray() || reply["messages"].toArray().size() > 32) {
                setError(QStringLiteral("节点心跳身份或消息格式不匹配。"));
                return;
            }
            auto current = peer(id);
            if (current.isEmpty() || current["state"] == Revoked)
                return;
            if (current["state"] != reply["state"]) {
                current["state"] = reply["state"];
                if (!putPeer(current, &error)) {
                    setError(error);
                    return;
                }
            }
            m_seen[id] = QDateTime::currentMSecsSinceEpoch();
            if (current["state"] != Active) {
                emit changed();
                return;
            }
            if (!acceptMessages(id, reply["messages"].toArray(), Incoming, &error)) {
                setError(error);
                return;
            }
            // 每次只发送一条持久待发消息，失败保留同一ID，下轮重试不会重复入库。
            for (auto v : m_data["messages"].toArray()) {
                const auto msg = v.toObject();
                if (msg["peer"] != id || msg["direction"] != Outgoing || msg["state"] != 0)
                    continue;
                if (m_requests >= 4)
                    return;
                m_busy.insert(id);
                request(current, "message",
                        {{"connection", id},
                         {"node", m_node},
                         {"message", QJsonObject{{"id", msg["id"]}, {"text", msg["text"]}}}},
                        [this, id, mid = msg["id"], node](QJsonObject reply, QString error) {
                            m_busy.remove(id);
                            if (!error.isEmpty()) {
                                m_peerErrors[id] = error;
                                emit changed();
                                return;
                            }
                            m_peerErrors.remove(id);
                            if (reply["node"] != node || reply["connection"] != id || reply["id"] != mid) {
                                setError(QStringLiteral("节点消息回执不匹配。"));
                                return;
                            }
                            auto d = m_data;
                            auto messages = d["messages"].toArray();
                            for (qsizetype i = 0; i < messages.size(); ++i) {
                                auto m = messages[i].toObject();
                                if (m["id"] == mid && m["peer"] == id) {
                                    m["state"] = 1;
                                    messages[i] = m;
                                    break;
                                }
                            }
                            d["messages"] = messages;
                            if (!save(d, &error))
                                setError(error);
                        });
                break;
            }
        });
}
} // namespace exagent::lan
