#include "builtin_catalog.h"
#include "plugins/lan_nodes/node_service.h"
#include "plugins/lan_nodes/node_protocol.h"
#include "plugins/network_workers/network_service.h"
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QRegularExpression>
namespace exagent::plugins {
namespace {
QJsonObject read(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 32768) return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}
}
QJsonObject builtinCatalog(control::Host &host, QString *error) {
    const auto index = read(":/builtin-plugins/builtin/catalog.json");
    QJsonArray items;
    QSet<QString> ids;
    if (index["version"] != 1 || !index["plugins"].isArray() || index["plugins"].toArray().size() > 64) {
        *error = QStringLiteral("内置插件目录无效。"); return {};
    }
    for (auto value : index["plugins"].toArray()) {
        const auto id = value.toString();
        if (!QRegularExpression("^[a-z][a-z0-9_]{1,63}$").match(id).hasMatch() || ids.contains(id)) {
            *error = QStringLiteral("内置插件标识无效。"); return {};
        }
        auto row = read(":/builtin-plugins/" + id + "/builtin.json");
        if (row["version"] != 1 || row["id"] != id || !row["dependencies"].isArray()) {
            *error = QStringLiteral("内置插件描述无效。"); return {};
        }
        ids.insert(id);
        // 数字运行状态：0未装配、1可用、2运行中、3已停用、4异常、5忙碌。
        int state = int(PluginRuntimeState::Available), active = 0;
        row["enabled"] = 1;
        row["canChangeEnabled"] = 0;
        if (row["runtimeKind"] == 1 && !host.hasMethod(row["method"].toString())) state = int(PluginRuntimeState::NotLoaded);
        if (row["runtimeKind"] == 2) {
            const auto service = qobject_cast<lan::Service *>(host.chat.lanNodes());
            if (!service) state = int(PluginRuntimeState::NotLoaded);
            else {
                const auto status = service->status();
                row["enabled"] = status["enabled"].toInt();
                row["canChangeEnabled"] = status["writable"].toInt() == 1 && !host.chat.previewMode() ? 1 : 0;
                state = row["enabled"] == 0 ? int(PluginRuntimeState::Disabled) : status["state"].toInt() == lan::Hosting ? int(PluginRuntimeState::Running) :
                    status["state"].toInt() == lan::Starting ? int(PluginRuntimeState::Busy) : status["state"].toInt() == lan::HostFailed ? int(PluginRuntimeState::Failed) : int(PluginRuntimeState::Available);
                row["stopReason"] = service->disableReason();
                active = status["activeRequests"].toInt();
            }
        } else if (row["runtimeKind"] == 3) {
            active = host.chat.agent()->busy() ? 1 : 0;
            state = active ? int(PluginRuntimeState::Running) : int(PluginRuntimeState::Available);
        } else if (row["runtimeKind"] == 4) {
            const auto collaboration = qobject_cast<mesh::Service *>(host.chat.networkWorkers());
            state = !collaboration || !collaboration->ready() ? int(PluginRuntimeState::NotLoaded) : int(PluginRuntimeState::Available);
            bool running = false;
            if (collaboration) {
                auto tasks = collaboration->jobs();
                tasks.append(collaboration->receipts());
                // 接收端任务同样占用协作生命周期；待审批或待核对只标忙碌，不冒充正在执行。
                for (const auto &v : tasks) {
                    const auto s = v.toMap()["state"].toInt();
                    if (s <= mesh::Working || s == mesh::Uncertain) ++active;
                    running = running || s == mesh::Working;
                }
            }
            if (active) state = running ? int(PluginRuntimeState::Running) : int(PluginRuntimeState::Busy);
        }
        row["runtimeState"] = state;
        row["activeTasks"] = active;
        items.append(row);
    }
    for (auto value : items) for (auto dependency : value.toObject()["dependencies"].toArray())
        if (!ids.contains(dependency.toString())) {
            *error = QStringLiteral("内置插件依赖不存在。"); return {};
        }
    return {{"items", items}};
}
QJsonObject enableBuiltin(control::Host &host, const QJsonObject &p, QString *error) {
    // 第一批只有LAN已实现完整的拒绝新任务、检查在途状态与资源停止；其他模块不能伪装可卸载。
    if (p["id"] != "lan_nodes") {
        *error = QStringLiteral("此内置插件与宿主共享生命周期，不能单独停用。"); return {};
    }
    return host.invoke("lan.set-enabled", {{"enabled", p["enabled"]}}, error);
}
}
