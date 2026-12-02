#include "node_store.h"
#include "domain/ipc/protocol.h"
#include "node_protocol.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
namespace exagent::lan {
namespace {
bool digest(QJsonValue v) {
    return v.isString() && QRegularExpression("^[a-f0-9]{64}$").match(v.toString()).hasMatch();
}
} // namespace
Store::Store() {
    m_root = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/lan-nodes";
    m_data = {{"version", 1}, {"peers", QJsonArray{}}, {"messages", QJsonArray{}}};
    // 节点凭据只保存在私有目录；损坏或被其他宿主占用时，不退回空配置覆盖。
    if (QFileInfo(m_root).isSymLink() || !QDir().mkpath(m_root) ||
        !QFile::setPermissions(m_root, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner)) {
        m_error = QStringLiteral("节点私有目录不可写。");
        return;
    }
    m_lock = std::make_unique<QLockFile>(m_root + "/owner.lock");
    m_lock->setStaleLockTime(0);
    if (!m_lock->tryLock(0)) {
        m_lock.reset();
        m_error = QStringLiteral("节点目录正在其他宿主使用。");
        return;
    }
    const auto path = m_root + "/registry.json";
    QFile f(path);
    if (!f.exists())
        return;
    const auto exposed = QFile::ReadGroup | QFile::WriteGroup | QFile::ExeGroup | QFile::ReadOther |
                         QFile::WriteOther | QFile::ExeOther;
    if (QFileInfo(path).isSymLink() || (QFileInfo(path).permissions() & exposed) ||
        !f.open(QIODevice::ReadOnly) || f.size() > 2 * 1024 * 1024) {
        m_error = QStringLiteral("节点配置权限或容量无效。");
        return;
    }
    auto d = QJsonDocument::fromJson(f.readAll()).object();
    if (!valid(d)) {
        m_error = QStringLiteral("节点配置损坏，已保留文件并停止通信。");
        return;
    }
    m_data = d;
}
bool Store::valid(const QJsonObject &d) const {
    if (d.size() != 3 || d["version"] != 1 || !d["peers"].isArray() || !d["messages"].isArray() ||
        d["peers"].toArray().size() > 64 || d["messages"].toArray().size() > 1024)
        return false;
    QSet<QString> ids;
    for (auto v : d["peers"].toArray()) {
        const auto p = v.toObject();
        const auto id = p["id"].toString();
        if (!uuid(id) || ids.contains(id) || !uuid(p["node"].toString()) || !p["name"].isString() ||
            p["name"].toString().size() > 80 || !ipc::integer(p["direction"], 1, 2) ||
            !ipc::integer(p["state"], 0, 2) || !digest(p["tokenHash"]))
            return false;
        if (p["direction"] == Outgoing &&
            (!endpoint(p["origin"].toString()) || !digest(p["pin"]) || !digest(p["token"]) ||
             hash(p["token"].toString()) != p["tokenHash"].toString()))
            return false;
        if (p["direction"] == Incoming) {
            if (!p["workers"].isArray() || p["workers"].toArray().size() > 128 ||
                !p["dispatches"].isArray() || p["dispatches"].toArray().size() > 128)
                return false;
            QSet<QString> workers, dispatches;
            for (auto w : p["workers"].toArray()) {
                if (!uuid(w.toString()) || workers.contains(w.toString()))
                    return false;
                workers.insert(w.toString());
            }
            for (auto v : p["dispatches"].toArray()) {
                const auto row = v.toObject();
                if (row.size() != 2 || !uuid(row["id"].toString()) || !uuid(row["worker"].toString()) ||
                    dispatches.contains(row["id"].toString()))
                    return false;
                dispatches.insert(row["id"].toString());
            }
        }
        ids.insert(id);
    }
    QSet<QString> messages;
    for (auto v : d["messages"].toArray()) {
        const auto m = v.toObject();
        if (!uuid(m["id"].toString()) || messages.contains(m["id"].toString()) ||
            !ids.contains(m["peer"].toString()) || !ipc::integer(m["direction"], 1, 2) ||
            !ipc::integer(m["state"], 0, 1) || !m["text"].isString() || m["text"].toString().isEmpty() ||
            m["text"].toString().size() > 8192 || !m["createdAt"].isString())
            return false;
        messages.insert(m["id"].toString());
    }
    return true;
}
bool Store::save(const QJsonObject &d, QString *error) {
    const auto bytes = QJsonDocument(d).toJson(QJsonDocument::Compact);
    if (!ready() || !valid(d) || bytes.size() > 2 * 1024 * 1024 ||
        QFileInfo(m_root + "/registry.json").isSymLink()) {
        *error = m_error.isEmpty() ? QStringLiteral("节点配置无效或已达容量，请先导出保留记录。") : m_error;
        return false;
    }
    QSaveFile f(m_root + "/registry.json");
    f.setDirectWriteFallback(false);
    if (!f.open(QIODevice::WriteOnly) || !f.setPermissions(QFile::ReadOwner | QFile::WriteOwner) ||
        f.write(bytes) != bytes.size() || !f.commit()) {
        *error = QStringLiteral("节点资料保存失败，原记录保留。");
        return false;
    }
    m_data = d;
    return true;
}
} // namespace exagent::lan
