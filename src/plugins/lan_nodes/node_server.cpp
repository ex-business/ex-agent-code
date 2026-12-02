#include "domain/ipc/protocol.h"
#include "node_protocol.h"
#include "node_service.h"
#include "plugins/network_workers/protocol.h"
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
namespace exagent::lan {
namespace {
mobile::Response response(QJsonObject result, QString error = {}, int status = 200) {
    auto body = QJsonDocument(QJsonObject{{"ok", error.isEmpty()}, {"result", result}, {"error", error}})
                    .toJson(QJsonDocument::Compact);
    if (body.size() > 256 * 1024)
        return {413, "application/json", R"({"ok":false,"error":"节点响应超过容量。"})"};
    return {status, "application/json; charset=utf-8", body};
}
} // namespace
mobile::Response Service::serve(const mobile::Request &r) {
    if (!m_enabled) return response({}, QStringLiteral("节点插件已停用。"), 503);
    if (!m_host.chat.projects()->writable() || m_host.chat.previewMode() || !m_store.ready())
        return response({}, QStringLiteral("节点宿主不可写。"), 503);
    if (r.method == "GET" && r.path == "/pini/v1/info")
        return response({{"version", 1}, {"node", m_node}, {"name", m_name}});
    if (r.method != "POST")
        return response({}, QStringLiteral("不支持的节点请求。"), 404);
    const auto p = QJsonDocument::fromJson(r.body).object();
    const auto connection = p["connection"].toString();
    auto row = peer(connection);
    QString error;
    if (r.path == "/pini/v1/join") {
        const auto codeHash = hash(p["code"].toString());
        auto offer = m_offers.value(codeHash);
        const auto token = p["token"].toString();
        if (p.size() != 5 || !uuid(connection) || !uuid(p["node"].toString()) || p["node"] == m_node ||
            !p["name"].isString() || p["name"].toString().size() > 80 || token.size() != 64 ||
            offer["expires"].toDouble() <= QDateTime::currentMSecsSinceEpoch())
            return response({}, QStringLiteral("邀请已失效或加入参数无效。"), 403);
        // 一个邀请只绑定一次连接；同连接重试可以读回原结果，不能换身份复用邀请。
        if (!offer["connection"].toString().isEmpty() &&
            (offer["connection"] != connection || offer["node"] != p["node"] ||
             !sameSecret(offer["tokenHash"].toString(), hash(token))))
            return response({}, QStringLiteral("邀请已由另一连接使用。"), 403);
        if (!row.isEmpty()) {
            if (row["node"] != p["node"] || row["direction"] != Incoming ||
                !sameSecret(row["tokenHash"].toString(), hash(token)))
                return response({}, QStringLiteral("连接标识冲突。"), 403);
        } else {
            row = {{"id", connection},        {"node", p["node"]},         {"name", p["name"]},
                   {"direction", Incoming},   {"state", Pending},          {"tokenHash", hash(token)},
                   {"workers", QJsonArray{}}, {"dispatches", QJsonArray{}}};
            if (!putPeer(row, &error))
                return response({}, error, 409);
        }
        offer["connection"] = connection;
        offer["node"] = p["node"];
        offer["tokenHash"] = hash(token);
        m_offers[codeHash] = offer;
        return response({{"node", m_node}, {"connection", connection}, {"state", row["state"]}});
    }
    const auto bearer = r.headers.value("authorization");
    if (row.isEmpty() || row["direction"] != Incoming || p["node"] != row["node"] || bearer.size() != 71 ||
        !bearer.startsWith("Bearer ") ||
        !sameSecret(row["tokenHash"].toString(), hash(QString::fromLatin1(bearer.mid(7)))))
        return response({}, QStringLiteral("节点连接认证失败。"), 403);
    m_seen[connection] = QDateTime::currentMSecsSinceEpoch();
    if (r.path == "/pini/v1/leave") {
        row["state"] = Revoked;
        if (!putPeer(row, &error))
            return response({}, error, 409);
        return response({{"node", m_node}, {"state", Revoked}});
    }
    if (r.path == "/pini/v1/poll") {
        if (p.size() > 4 || (!p["intervalMs"].isUndefined() && !ipc::integer(p["intervalMs"], 3000, 90000)) ||
            (!p["acks"].isUndefined() && !p["acks"].isArray()) || p["acks"].toArray().size() > 32)
            return response({}, QStringLiteral("节点回执格式无效。"), 400);
        m_grace[connection] = p["intervalMs"].toInt(3000) * 2 + 8000;
        QJsonArray pending;
        if (row["state"] == Active) {
            auto d = m_data;
            auto messages = d["messages"].toArray();
            bool changed = false;
            int pendingBytes = 0;
            for (qsizetype i = 0; i < messages.size(); ++i) {
                auto message = messages[i].toObject();
                if (message["peer"] != connection || message["direction"] != Outgoing)
                    continue;
                if (p["acks"].toArray().contains(message["id"]) && message["state"] == 0) {
                    message["state"] = 1;
                    messages[i] = message;
                    changed = true;
                } else if (message["state"] == 0 && pending.size() < 32) {
                    const QJsonObject item{{"id", message["id"]}, {"text", message["text"]}};
                    const auto bytes = QJsonDocument(item).toJson(QJsonDocument::Compact).size() + 1;
                    // 按编码后的真实字节组包，避免长中文消息积压后整个批次永远返回413。
                    if (pendingBytes + bytes <= 128 * 1024) {
                        pending.append(item);
                        pendingBytes += bytes;
                    }
                }
            }
            if (changed) {
                d["messages"] = messages;
                if (!save(d, &error))
                    return response({}, error, 409);
            }
        }
        emit changed();
        return response(
            {{"node", m_node}, {"connection", connection}, {"state", row["state"]}, {"messages", pending}});
    }
    if (row["state"] != Active)
        return response({}, QStringLiteral("连接尚未批准或已撤销。"), 403);
    if (r.path == "/pini/v1/message") {
        if (p.size() != 3 || !p["message"].isObject() ||
            !acceptMessage(connection, p["message"].toObject(), Incoming, &error))
            return response({}, error.isEmpty() ? QStringLiteral("消息格式无效。") : error, 409);
        return response(
            {{"node", m_node}, {"connection", connection}, {"id", p["message"].toObject()["id"]}});
    }
    if (r.path == "/pini/v1/rpc") {
        const auto method = p["method"].toString();
        const auto params = p["params"].toObject();
        const QSet<QString> allowed{"mesh.capabilities", "mesh.receive", "mesh.status", "mesh.ack"};
        if (p.size() != 4 || !p["params"].isObject() || !allowed.contains(method))
            return response({}, QStringLiteral("网络节点不能调用此宿主接口。"), 403);
        // 只桥接既有协作协议，身份取自已批准连接；禁止客户端伪造另一监督节点。
        if (method == "mesh.receive") {
            const auto request = params["request"].toObject();
            if (request["ownerHost"] != row["node"] || request["targetHost"] != m_node)
                return response({}, QStringLiteral("派发来源或目标节点不匹配。"), 403);
        } else if (params["peer"] != row["node"])
            return response({}, QStringLiteral("协作身份不匹配。"), 403);
        auto grants = row["workers"].toArray();
        if (method == "mesh.receive") {
            const auto request = params["request"].toObject();
            if (!mesh::validRequest(request, &error))
                return response({}, error, 400);
            if (!grants.contains(request["worker"]))
                return response({}, QStringLiteral("此连接未获得该Worker的显式授权。"), 403);
            auto dispatches = row["dispatches"].toArray();
            bool exists = false;
            for (auto v : dispatches)
                if (v.toObject()["id"] == request["dispatch"]) {
                    if (v.toObject()["worker"] != request["worker"])
                        return response({}, QStringLiteral("连接派发身份冲突。"), 403);
                    exists = true;
                }
            if (!exists) {
                if (dispatches.size() >= 128)
                    return response({}, QStringLiteral("此连接的派发记录已达容量。"), 409);
                dispatches.append(QJsonObject{{"id", request["dispatch"]}, {"worker", request["worker"]}});
                row["dispatches"] = dispatches;
                if (!putPeer(row, &error))
                    return response({}, error, 409);
            }
        } else if (method != "mesh.capabilities") {
            bool allowed = false;
            for (auto v : row["dispatches"].toArray()) {
                auto d = v.toObject();
                if (d["id"] == params["dispatch"] && grants.contains(d["worker"]))
                    allowed = true;
            }
            if (!allowed)
                return response({}, QStringLiteral("派发不属于当前连接或Worker授权已撤销。"), 403);
        }
        auto result = m_host.invoke(method, params, &error);
        if (error.isEmpty() && method == "mesh.capabilities") {
            QJsonArray allowed;
            for (auto w : result["workers"].toArray())
                if (grants.contains(w.toObject()["id"]))
                    allowed.append(w);
            result["workers"] = allowed;
        }
        return response(result, error, error.isEmpty() ? 200 : 409);
    }
    return response({}, QStringLiteral("节点接口不存在。"), 404);
}
} // namespace exagent::lan
