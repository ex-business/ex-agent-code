#include "node_service.h"
#include "domain/ipc/protocol.h"
#include "node_protocol.h"
#include "plugins/network_workers/network_service.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkInterface>
#include <QSaveFile>
#include <QSettings>
#include <QSslCertificate>
#include <QStandardPaths>
#include <QSysInfo>
#include <QUrl>
#include <QUuid>
#include <algorithm>
namespace exagent::lan {
namespace {
QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
QString now() { return QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs); }
} // namespace
Service::Service(control::Host &h)
    : QObject(&h), m_host(h), m_data(m_store.read()), m_server(this) {
    const auto configured = QSettings().value("plugins/builtin/lan_nodes/enabled", 1);
    m_enabled = configured.toInt() == 1;
    m_node = h.chat.agent()->workerHost();
    m_name = QSysInfo::machineHostName().left(80);
    if (!m_store.ready())
        m_error = m_store.error();
    m_server.handle = [this](const mobile::Request &r) { return serve(r); };
    connect(&m_certificate, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this](int code, QProcess::ExitStatus exit) {
                if (m_closing || m_state != Starting)
                    return;
                if (code || exit != QProcess::NormalExit) {
                    m_state = HostFailed;
                    setError(QStringLiteral("节点TLS身份生成失败。"));
                    return;
                }
                // 只发布完整生成结果；中断的候选身份保留原目录，重试不会复用半套证书。
                for (const auto &name : {QString("node.key"), QString("node.crt")}) {
                    QFile source(m_generation + '/' + name);
                    QSaveFile target(m_store.root() + '/' + name);
                    target.setDirectWriteFallback(false);
                    if (!source.open(QIODevice::ReadOnly) || source.size() > 65536 ||
                        !target.open(QIODevice::WriteOnly) ||
                        !target.setPermissions(QFile::ReadOwner | QFile::WriteOwner)) {
                        m_state = HostFailed;
                        setError(QStringLiteral("节点TLS身份发布失败，候选文件已保留。"));
                        return;
                    }
                    const auto bytes = source.readAll();
                    if (bytes.isEmpty() || target.write(bytes) != bytes.size() || !target.commit()) {
                        m_state = HostFailed;
                        setError(QStringLiteral("节点TLS身份发布失败，候选文件已保留。"));
                        return;
                    }
                }
                beginHost(m_start);
            });
    connect(&m_certificate, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        if (!m_closing && m_state == Starting) {
            m_state = HostFailed;
            setError(QStringLiteral("无法启动TLS身份生成程序。"));
        }
    });
    const QList<QPair<QString, QSet<QString>>> commands{{"status", {}},
                                                        {"set-enabled", {"enabled"}},
                                                        {"peers", {}},
                                                        {"messages", {"limit", "after"}},
                                                        {"discovered", {}},
                                                        {"start", {"address", "port", "name"}},
                                                        {"stop", {}},
                                                        {"offer", {}},
                                                        {"discover", {}},
                                                        {"join", {"invitation"}},
                                                        {"approve", {"peer", "state"}},
                                                        {"send", {"peer", "id", "text"}},
                                                        {"retry", {"peer"}},
                                                        {"worker-grant", {"peer", "worker", "state"}},
                                                        {"leave", {"peer"}},
                                                        {"message", {"id"}}};
    for (auto c : commands)
        h.add("lan." + c.first, c.second,
              [this, a = c.first](const QJsonObject &p, QString *e) { return execute(a, p, e); });
    h.chat.setLanNodes(this);
    connect(&m_timer, &QTimer::timeout, this, &Service::pump);
    m_timer.setInterval(3000);
    if (m_enabled) m_timer.start();
    connect(&m_search, &QUdpSocket::readyRead, this, [this] {
        int budget = 64;
        while (m_search.hasPendingDatagrams() && budget-- > 0) {
            QHostAddress source;
            quint16 port;
            QByteArray bytes(2048, Qt::Uninitialized);
            const auto n = m_search.readDatagram(bytes.data(), bytes.size(), &source, &port);
            if (n <= 0 || n > 1024 || !localAddress(source))
                continue;
            const auto row = QJsonDocument::fromJson(bytes.left(n)).object();
            const auto id = row["node"].toString();
            if (row["protocol"] != "pini-lan/1" || row["type"] != "offer" || !uuid(id) || id == m_node ||
                !endpoint(row["origin"].toString()) ||
                QHostAddress(QUrl(row["origin"].toString()).host()) != source ||
                row["pin"].toString().size() != 64 || row["name"].toString().size() > 80 ||
                (!m_found.contains(id) && m_found.size() >= 64))
                continue;
            // 发现数据只作未信任提示，不自动建立连接或授予执行权限。
            auto safe = row;
            safe["seen"] = double(QDateTime::currentMSecsSinceEpoch());
            m_found[id] = safe;
            emit changed();
        }
    });
}
Service::~Service() {
    // QObject基类尚未开始析构，先断开异步来源，防止成员已销毁后同步回调写入。
    m_closing = true;
    m_timer.stop();
    disconnect(&m_timer, nullptr, this, nullptr);
    disconnect(&m_certificate, nullptr, this, nullptr);
    disconnect(&m_listener, nullptr, this, nullptr);
    disconnect(&m_search, nullptr, this, nullptr);
    if (m_http) {
        disconnect(m_http.get(), nullptr, this, nullptr);
        m_http.reset();
    }
    m_server.handle = {};
    m_server.stop();
    m_listener.close();
    m_search.close();
    if (m_certificate.state() != QProcess::NotRunning) {
        m_certificate.kill();
        m_certificate.waitForFinished(1000);
    }
}
void Service::setError(QString e) {
    m_error = std::move(e);
    emit changed();
}
QVariantMap Service::status() const {
    QVariantList addresses, loopback;
    for (const auto &ip : QNetworkInterface::allAddresses())
        if (localAddress(ip)) {
            if (ip.isLoopback())
                loopback.append(ip.toString());
            else
                addresses.append(ip.toString());
        }
    addresses.append(loopback);
    return {{"state", m_state},
            {"enabled", m_enabled ? 1 : 0}, {"activeRequests", m_requests},
            {"node", m_node},
            {"name", m_name},
            {"origin", m_server.origin()},
            {"fingerprint", m_pin},
            {"addresses", addresses},
            {"writable", m_store.ready() && m_host.chat.projects()->writable() ? 1 : 0}};
}
QVariantList Service::peers() const {
    QVariantList out;
    const auto time = QDateTime::currentMSecsSinceEpoch();
    for (auto v : m_data["peers"].toArray()) {
        auto row = publicPeer(v.toObject());
        row["lastError"] = m_peerErrors.value(row["id"].toString());
        row["online"] =
            row["state"] == Active && m_seen.value(row["id"].toString()) >
                                          time - qMax<qint64>(12000, m_grace.value(row["id"].toString()))
                ? 1
                : 0;
        out.append(row.toVariantMap());
    }
    return out;
}
QVariantList Service::messages() const { return m_data["messages"].toArray().toVariantList(); }
QVariantList Service::discovered() const {
    QVariantList out;
    for (auto row : m_found)
        if (row["seen"].toDouble() > QDateTime::currentMSecsSinceEpoch() - 30000)
            out.append(row.toVariantMap());
    return out;
}
QJsonObject Service::peer(const QString &id) const {
    for (auto v : m_data["peers"].toArray())
        if (v.toObject()["id"] == id)
            return v.toObject();
    return {};
}
bool Service::save(QJsonObject d, QString *e) {
    if (!m_host.chat.projects()->writable() || m_host.chat.previewMode()) {
        *e = QStringLiteral("只读实例不能更改节点连接。");
        return false;
    }
    if (!m_store.save(d, e))
        return false;
    m_data = d;
    emit changed();
    return true;
}
bool Service::putPeer(QJsonObject row, QString *e) {
    auto d = m_data;
    auto peers = d["peers"].toArray();
    bool found = false;
    for (qsizetype i = 0; i < peers.size(); ++i)
        if (peers[i].toObject()["id"] == row["id"]) {
            peers[i] = row;
            found = true;
            break;
        }
    if (!found)
        peers.append(row);
    d["peers"] = peers;
    return save(d, e);
}
QVariantMap Service::operate(const QString &action, const QVariantMap &params) {
    QString e;
    const auto result = m_host.invoke("lan." + action, QJsonObject::fromVariantMap(params), &e);
    return {{"ok", e.isEmpty()}, {"result", result.toVariantMap()}, {"error", e}};
}
void Service::beginHost(const QJsonObject &p) {
    if (!m_server.start(p["address"].toString(), p["port"].toInt(), m_store.root() + "/node.crt",
                        m_store.root() + "/node.key", &m_error)) {
        m_state = HostFailed;
        emit changed();
        return;
    }
    QFile f(m_store.root() + "/node.crt");
    if (!f.open(QIODevice::ReadOnly)) {
        m_server.stop();
        m_state = HostFailed;
        setError(QStringLiteral("无法读取节点TLS证书。"));
        return;
    }
    const auto certs = QSslCertificate::fromData(f.readAll());
    if (certs.isEmpty()) {
        m_server.stop();
        m_state = HostFailed;
        setError(QStringLiteral("节点TLS证书无效。"));
        return;
    }
    m_pin = QString::fromLatin1(certs.first().digest(QCryptographicHash::Sha256).toHex());
    m_state = Hosting;
    m_error.clear();
    listenDiscovery();
    emit changed();
}
QJsonObject Service::execute(const QString &a, const QJsonObject &p, QString *e) {
    if (a == "status")
        return QJsonObject::fromVariantMap(status());
    if (a == "peers")
        return {{"items", QJsonArray::fromVariantList(peers())}};
    if (a == "messages") {
        QJsonArray rows;
        for (auto v : m_data["messages"].toArray()) {
            auto row = v.toObject();
            row["text"] = row["text"].toString().left(256);
            rows.append(row);
        }
        return control::paginate(rows, p, e);
    }
    if (a == "message") {
        for (auto v : m_data["messages"].toArray())
            if (v.toObject()["id"] == p["id"])
                return v.toObject();
        *e = QStringLiteral("节点消息不存在。");
        return {};
    }
    if (a == "discovered")
        return {{"items", QJsonArray::fromVariantList(discovered())}};
    if (!m_store.ready() || !m_host.chat.projects()->writable() || m_host.chat.previewMode()) {
        *e = m_store.error().isEmpty() ? QStringLiteral("节点服务只读，不能启动或加入。") : m_store.error();
        return {};
    }
    if (a == "set-enabled") {
        if (!ipc::integer(p["enabled"], 0, 1)) { *e = QStringLiteral("enabled 必须为 0 或 1。"); return {}; }
        if (!setEnabled(p["enabled"].toInt(), e)) return {};
        return QJsonObject::fromVariantMap(status());
    }
    if (!m_enabled) { *e = QStringLiteral("局域网节点插件已停用，请先在插件管理中启用。"); return {}; }
    // 桌面原有装配不变；后台实例只在用户启用LAN时装配同一协作服务。
    if ((a == "start" || a == "join") && !m_host.chat.networkWorkers())
        new mesh::Service(m_host);
    if (a == "start") {
        if (m_certificate.state() != QProcess::NotRunning || m_state == Starting || m_state == Hosting ||
            !ipc::integer(p["port"], 1, 65535) || !localAddress(QHostAddress(p["address"].toString())) ||
            !QNetworkInterface::allAddresses().contains(QHostAddress(p["address"].toString())) ||
            (!p["name"].isUndefined() && (!p["name"].isString() || p["name"].toString().trimmed().isEmpty() ||
                                          p["name"].toString().size() > 80))) {
            *e = QStringLiteral("请选择本机局域网IPv4地址、有效端口与节点名称；启动前请先停止旧监听。");
            return {};
        }
        if (!p["name"].toString().isEmpty())
            m_name = p["name"].toString();
        m_state = Starting;
        m_start = p;
        m_error.clear();
        emit changed();
        const auto cert = m_store.root() + "/node.crt", key = m_store.root() + "/node.key";
        if (QFileInfo(cert).isSymLink() || QFileInfo(key).isSymLink()) {
            m_state = HostFailed;
            *e = QStringLiteral("节点TLS文件不允许符号链接。");
            return {};
        }
        if (QFileInfo::exists(cert) != QFileInfo::exists(key)) {
            if (!m_data["peers"].toArray().isEmpty()) {
                m_state = HostFailed;
                *e = QStringLiteral("已配对节点的TLS身份不完整，请恢复原身份文件，不能自动换证书。");
                return {};
            }
            const auto retained = m_store.root() + "/interrupted-" + newId();
            for (const auto &path : {cert, key})
                if (QFileInfo::exists(path) &&
                    !QFile::rename(path, retained + (path == key ? ".key" : ".crt"))) {
                    m_state = HostFailed;
                    *e = QStringLiteral("无法保留中断的TLS身份文件。");
                    return {};
                }
        }
        if (QFileInfo::exists(cert) && QFileInfo::exists(key))
            beginHost(p);
        else {
            const auto openssl = QStandardPaths::findExecutable("openssl");
            if (openssl.isEmpty()) {
                m_state = HostFailed;
                *e = QStringLiteral("未找到OpenSSL，无法生成节点TLS身份。");
                return {};
            }
            m_generation = m_store.root() + "/identity-" + newId();
            if (!QDir().mkpath(m_generation) ||
                !QFile::setPermissions(m_generation,
                                       QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner)) {
                m_state = HostFailed;
                *e = QStringLiteral("无法准备TLS身份候选目录。");
                return {};
            }
            m_certificate.setProgram(openssl);
            m_certificate.setArguments({"req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout",
                                        m_generation + "/node.key", "-out", m_generation + "/node.crt",
                                        "-days", "365", "-subj", "/CN=Pini-" + m_node});
            m_certificate.setStandardOutputFile(QProcess::nullDevice());
            m_certificate.setStandardErrorFile(QProcess::nullDevice());
            m_certificate.start();
            QTimer::singleShot(10000, this, [this, generation = m_generation] {
                if (generation == m_generation && m_certificate.state() != QProcess::NotRunning)
                    m_certificate.kill();
            });
        }
        return QJsonObject::fromVariantMap(status());
    }
    if (a == "stop") {
        m_state = Stopped;
        m_offers.clear();
        m_server.stop();
        m_listener.close();
        if (m_certificate.state() != QProcess::NotRunning)
            m_certificate.kill();
        emit changed();
        return {{"state", Stopped}};
    }
    if (a == "offer") {
        if (m_state != Hosting) {
            *e = QStringLiteral("请先启动节点服务器。");
            return {};
        }
        m_offers.clear();
        const auto code = secret();
        m_offers[hash(code)] = {{"expires", double(QDateTime::currentMSecsSinceEpoch() + 300000)}};
        const QJsonObject invitation{{"version", 1},   {"node", m_node},
                                     {"name", m_name}, {"origin", m_server.origin()},
                                     {"pin", m_pin},   {"code", code}};
        return {{"invitation", QString::fromUtf8(QJsonDocument(invitation).toJson(QJsonDocument::Compact))},
                {"expiresIn", 300}};
    }
    if (a == "discover") {
        for (auto it = m_found.begin(); it != m_found.end();)
            if (it.value()["seen"].toDouble() < QDateTime::currentMSecsSinceEpoch() - 30000)
                it = m_found.erase(it);
            else
                ++it;
        discover();
        return {{"state", 1}};
    }
    if (a == "approve") {
        auto row = peer(p["peer"].toString());
        const int value = p["state"].toInt(-1);
        if (row.isEmpty() || row["direction"] != Incoming || !ipc::integer(p["state"], 1, 2) ||
            row["state"] == Revoked || (value == Active && row["state"] != Pending)) {
            *e = QStringLiteral("连接状态不允许此操作；撤销后需重新配对。");
            return {};
        }
        row["state"] = value;
        if (!putPeer(row, e))
            return {};
        return publicPeer(row);
    }
    if (a == "worker-grant") {
        auto row = peer(p["peer"].toString());
        const auto worker = p["worker"].toString();
        auto *mesh = qobject_cast<mesh::Service *>(m_host.chat.networkWorkers());
        bool published = false;
        if (mesh)
            for (auto v : mesh->workers()) {
                auto w = v.toMap();
                if (w.value("id") == worker && w.value("peer").toString() == row["node"].toString() &&
                    w.value("enabled").toInt() == 1)
                    published = true;
            }
        if (row["direction"] != Incoming || row["state"] != Active || !uuid(worker) ||
            !ipc::integer(p["state"], 0, 1) || (p["state"] == 1 && !published)) {
            *e = QStringLiteral("请先将本机Worker发布给对方节点，再按当前连接逐项授权。");
            return {};
        }
        auto workers = row["workers"].toArray();
        QJsonArray next;
        for (auto w : workers)
            if (w != worker)
                next.append(w);
        if (p["state"] == 1)
            next.append(worker);
        row["workers"] = next;
        if (!putPeer(row, e))
            return {};
        return publicPeer(row);
    }
    if (a == "leave") {
        auto row = peer(p["peer"].toString());
        if (row["direction"] != Outgoing) {
            *e = QStringLiteral("请选择已加入的远端连接。");
            return {};
        }
        auto stopped = row;
        stopped["state"] = Revoked;
        if (!putPeer(stopped, e))
            return {};
        request(row, "leave", {{"connection", row["id"]}, {"node", m_node}},
                [this](QJsonObject, QString error) {
                    if (!error.isEmpty())
                        setError(QStringLiteral("本机已离开；远端未确认，请托管端核对连接。"));
                });
        return publicPeer(stopped);
    }
    if (a == "join") {
        if (!p["invitation"].isString() || p["invitation"].toString().size() > 2048) {
            *e = QStringLiteral("邀请内容无效。");
            return {};
        }
        const auto invitation = QJsonDocument::fromJson(p["invitation"].toString().toUtf8()).object();
        const auto isDigest = [](QString s) {
            return s.size() == 64 && std::all_of(s.begin(), s.end(), [](QChar c) {
                       return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
                   });
        };
        if (invitation.size() != 6 || invitation["version"] != 1 || !uuid(invitation["node"].toString()) ||
            invitation["node"] == m_node || !endpoint(invitation["origin"].toString()) ||
            !isDigest(invitation["pin"].toString()) || !isDigest(invitation["code"].toString()) ||
            invitation["name"].toString().size() > 80) {
            *e = QStringLiteral("需要包含节点身份、HTTPS地址、证书指纹与配对码的完整邀请。");
            return {};
        }
        auto row = QJsonObject{{"id", newId()},
                               {"node", invitation["node"]},
                               {"name", invitation["name"]},
                               {"origin", invitation["origin"]},
                               {"pin", invitation["pin"]},
                               {"token", secret()},
                               {"state", Pending},
                               {"direction", Outgoing}};
        row["tokenHash"] = hash(row["token"].toString());
        if (!putPeer(row, e))
            return {};
        request(row, "join",
                {{"connection", row["id"]},
                 {"node", m_node},
                 {"name", m_name},
                 {"token", row["token"]},
                 {"code", invitation["code"]}},
                [this, row](QJsonObject reply, QString error) {
                    if (!error.isEmpty()) {
                        m_peerErrors[row["id"].toString()] = error;
                        emit changed();
                        return;
                    }
                    m_peerErrors.remove(row["id"].toString());
                    if (reply["node"] != row["node"] || reply["connection"] != row["id"] ||
                        reply["state"] != Pending) {
                        setError(QStringLiteral("配对响应身份不匹配。"));
                        return;
                    }
                    m_seen[row["id"].toString()] = QDateTime::currentMSecsSinceEpoch();
                    emit changed();
                });
        return publicPeer(row);
    }
    if (a == "retry") {
        const auto row = peer(p["peer"].toString());
        if (row.isEmpty() || row["direction"] != Outgoing || row["state"] == Revoked) {
            *e = QStringLiteral("请选择尚未撤销的远端连接。");
            return {};
        }
        syncPeer(row);
        return {{"state", 1}};
    }
    if (a == "send") {
        const auto row = peer(p["peer"].toString());
        if (row.isEmpty() || row["state"] != Active) {
            *e = QStringLiteral("请先批准节点连接。");
            return {};
        }
        const auto id = p["id"].isUndefined() ? newId() : p["id"].toString();
        QJsonObject message{{"id", id}, {"text", p["text"]}};
        if (!acceptMessage(row["id"].toString(), message, Outgoing, e))
            return {};
        pump();
        return {{"id", id}};
    }
    *e = QStringLiteral("未知节点操作。");
    return {};
}
bool Service::acceptMessage(const QString &connection, QJsonObject message, int direction, QString *error) {
    return acceptMessages(connection, QJsonArray{message}, direction, error);
}
bool Service::acceptMessages(const QString &connection, const QJsonArray &batch, int direction,
                             QString *error) {
    auto d = m_data;
    auto rows = d["messages"].toArray();
    bool changed = false;
    for (auto v : batch) {
        const auto message = v.toObject();
        if (!v.isObject() || !uuid(message["id"].toString()) || !message["text"].isString() ||
            message["text"].toString().isEmpty() || message["text"].toString().size() > 8192) {
            *error = QStringLiteral("节点消息标识或正文无效。");
            return false;
        }
        bool duplicate = false;
        for (auto oldValue : rows) {
            const auto old = oldValue.toObject();
            if (old["id"] == message["id"]) {
                if (old["peer"] != connection || old["text"] != message["text"] ||
                    old["direction"] != direction) {
                    *error = QStringLiteral("消息标识已存在且内容不一致。");
                    return false;
                }
                duplicate = true;
                break;
            }
        }
        if (duplicate)
            continue;
        rows.append(QJsonObject{{"id", message["id"]},
                                {"text", message["text"]},
                                {"peer", connection},
                                {"direction", direction},
                                {"state", direction == Incoming ? 1 : 0},
                                {"createdAt", now()}});
        changed = true;
    }
    // 一批消息一次落盘，避免离线补齐时每条消息都重写整个账本和刷新界面。
    if (!changed)
        return true;
    d["messages"] = rows;
    return save(d, error);
}
} // namespace exagent::lan
