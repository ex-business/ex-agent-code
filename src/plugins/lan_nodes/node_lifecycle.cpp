#include "node_service.h"
#include "node_protocol.h"
#include "plugins/network_workers/network_service.h"
#include <QJsonArray>
#include <QSettings>
namespace exagent::lan {
QString Service::disableReason() const {
    if (!m_enabled) return {};
    if (m_requests || !m_waiting.isEmpty() || !m_callbacks.isEmpty() || m_state == Starting ||
        m_certificate.state() != QProcess::NotRunning)
        return QStringLiteral("节点仍有在途请求或身份准备，请等待结束后再停用。");
    QSet<QString> dispatches, connections;
    for (auto value : m_data["peers"].toArray()) {
        const auto p = value.toObject();
        connections.insert(p["id"].toString());
        if (p["state"] == Active && !p["workers"].toArray().isEmpty())
            return QStringLiteral("请先在节点连接中撤回 Worker 授权，再停用插件。");
        for (auto d : p["dispatches"].toArray()) dispatches.insert(d.toObject()["id"].toString());
    }
    const auto collaboration = qobject_cast<mesh::Service *>(m_host.chat.networkWorkers());
    if (collaboration && !collaboration->ready())
        return QStringLiteral("协作状态尚未完成恢复，请稍后再停用节点插件。");
    if (!collaboration && !dispatches.isEmpty())
        return QStringLiteral("节点存在协作记录，需先恢复任务状态再停用。");
    if (collaboration) {
        QSet<QString> hosts;
        for (const auto &v : collaboration->hosts()) {
            const auto h = v.toMap();
            if (h["transport"].toInt() == 2 && connections.contains(h["connection"].toString()))
                hosts.insert(h["id"].toString());
        }
        // 未明确结算的任务包括Uncertain，不能因撤回Worker授权就切断结果核对。
        const auto unsettled = [](int s) { return s <= mesh::Working || s == mesh::Uncertain; };
        for (const auto &v : collaboration->jobs()) {
            const auto row = v.toMap();
            const auto target = row["target"].toString();
            const auto requested = row["host"].toString();
            const bool usesLan = !target.isEmpty() ? hosts.contains(target)
                : !requested.isEmpty() ? hosts.contains(requested) : !hosts.isEmpty();
            if (usesLan && unsettled(row["state"].toInt()))
                return QStringLiteral("节点仍有未完成或待核对的协作任务，请先处理任务。");
        }
        for (const auto &v : collaboration->receipts()) {
            const auto row = v.toMap();
            if (dispatches.contains(row["id"].toString()) && unsettled(row["state"].toInt()))
                return QStringLiteral("节点仍有未完成或待核对的协作任务，请先处理任务。");
        }
    }
    return {};
}
bool Service::setEnabled(int enabled, QString *error) {
    if (enabled == int(m_enabled)) return true;
    if (!enabled && !(*error = disableReason()).isEmpty()) return false;
    QSettings settings;
    const auto key = QStringLiteral("plugins/builtin/lan_nodes/enabled");
    settings.setValue(key, enabled); settings.sync();
    if (settings.status() != QSettings::NoError) {
        settings.setValue(key, int(m_enabled));
        *error = QStringLiteral("节点插件启停配置保存失败，运行状态保持不变。"); return false;
    }
    // 只在检查与持久化都通过后停掉入口；连接、消息及原派发ID全部保留。
    m_enabled = enabled == 1;
    if (!m_enabled) {
        m_timer.stop(); m_server.stop(); m_listener.close(); m_search.close();
        m_offers.clear(); m_seen.clear(); m_state = Stopped;
        if (m_http) { disconnect(m_http.get(), nullptr, this, nullptr); m_http.reset(); }
    } else m_timer.start();
    qInfo() << "局域网节点插件启停配置已更新，状态：" << enabled;
    emit changed(); return true;
}
}
