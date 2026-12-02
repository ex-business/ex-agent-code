#include "http_worker.h"
#include "node_protocol.h"
#include "infrastructure/ipc/rpc_channel.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QSslCertificate>
#include <QSslError>
#include <QSslSocket>
#include <cstdio>
#include <memory>
namespace exagent::lan {
int runHttpWorker(int argc, char **argv) {
    QCoreApplication app(argc, argv);
#ifdef Q_OS_MACOS
    // macOS客户端使用系统TLS，避免与桌面服务端共享OpenSSL证书解析状态；不改变其他模块后端。
    if (!QSslSocket::setActiveBackend(QStringLiteral("securetransport"))) {
        qCritical("局域网客户端无法启用系统TLS后端，已拒绝降级连接。"); return 2;
    }
#endif
    const auto args = app.arguments();
    const auto option = args.indexOf("--socket");
    QFile input;
    if (option < 0 || option + 1 >= args.size() || !input.open(stdin, QIODevice::ReadOnly)) return 2;
    const auto token = QString::fromUtf8(input.readLine(256)).trimmed();
    if (token.size() != 64) return 2;
    auto *socket = new QLocalSocket;
    QNetworkAccessManager network;
    network.setProxy(QNetworkProxy::NoProxy);
    ipc::RpcChannel channel(socket);
    const auto epoch = ipc::newId();
    QString hello;
    bool ready = false;
    int active = 0;
    QObject::connect(socket, &QLocalSocket::connected, &app, [&] {
        hello = channel.request("protocol.hello", {{"version", ipc::Version}, {"token", token},
            {"producerId", "lan-http"}, {"producerEpoch", epoch},
            {"capabilities", QJsonArray{"system.ping", "stream.resume", "lan.request"}}}, 3000);
    });
    QObject::connect(&channel, &ipc::RpcChannel::responseReceived, &app, [&](QString id, QJsonValue value) {
        if (id != hello) return;
        const auto result = value.toObject();
        if (!ipc::integer(result["version"], ipc::Version, ipc::Version) || result["afterSequence"] != 0) {
            app.exit(2); return;
        }
        ready = true;
    });
    QObject::connect(&channel, &ipc::RpcChannel::requestFailed, &app, [&](QString id, int, QString) { if (id == hello) app.exit(2); });
    QObject::connect(&channel, &ipc::RpcChannel::disconnected, &app, [&] { app.quit(); });
    QObject::connect(socket, &QLocalSocket::errorOccurred, &app, [&](QLocalSocket::LocalSocketError) { app.exit(2); });
    QObject::connect(&channel, &ipc::RpcChannel::requestReceived, &app,
        [&](QString id, QString method, QJsonObject params) {
        if (!ready) { channel.reject(id, -32000, QStringLiteral("节点后台尚未就绪。")); return; }
        if (method == "system.ping") {
            channel.respond(id, QJsonObject{{"epoch", epoch}, {"processId", double(app.applicationPid())},
                {"backend", QSslSocket::activeBackend()}}); return;
        }
        if (method == "system.shutdown") {
            channel.respond(id, QJsonObject{}); QTimer::singleShot(50, &app, &QCoreApplication::quit); return;
        }
        if (method == "stream.resume" && params["afterSequence"] == 0) {
            channel.respond(id, QJsonObject{{"afterSequence", 0}}); return;
        }
        const auto path = params["path"].toString();
        const auto data = QJsonDocument(params["body"].toObject()).toJson(QJsonDocument::Compact);
        const auto pin = params["pin"].toString();
        const auto bearer = params["token"].toString();
        if (method != "lan.request" || active >= 4 || !endpoint(params["origin"].toString()) ||
            !QStringList{"join", "poll", "message", "leave", "rpc"}.contains(path) || data.size() > 65536 ||
            pin.size() != 64 || bearer.size() != 64 || !params["body"].isObject()) {
            channel.reject(id, -32602, QStringLiteral("节点后台请求格式无效或容量已满。")); return;
        }
        QNetworkRequest request(QUrl(params["origin"].toString() + "/pini/v1/" + path));
        // 小于宿主RPC的5秒截止时间，保证失败可及时回传；重试仍由持久消息原ID控制。
        request.setTransferTimeout(3500);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        request.setRawHeader("Authorization", "Bearer " + bearer.toLatin1());
        auto *reply = network.post(request, data);
        ++active;
        QTimer::singleShot(3500, reply, [reply] { if (!reply->isFinished()) reply->abort(); });
        auto pinned = [reply, pin] {
            const auto certificate = reply->sslConfiguration().peerCertificate();
            const auto now = QDateTime::currentDateTimeUtc();
            return !certificate.isNull() && certificate.effectiveDate() <= now && certificate.expiryDate() > now &&
                sameSecret(QString::fromLatin1(certificate.digest(QCryptographicHash::Sha256).toHex()), pin);
        };
        QObject::connect(reply, &QNetworkReply::sslErrors, &app, [reply, pinned](const QList<QSslError> &errors) {
            if (!pinned()) return;
            for (const auto &e : errors)
                // SecureTransport把自签名身份报告为CertificateUntrusted；仅在叶指纹与有效期已匹配后接受。
                if (e.error() != QSslError::CertificateUntrusted && e.error() != QSslError::SelfSignedCertificate && e.error() != QSslError::SelfSignedCertificateInChain &&
                    e.error() != QSslError::HostNameMismatch) return;
            reply->ignoreSslErrors(errors);
        });
        QObject::connect(reply, &QNetworkReply::encrypted, &app, [reply, pinned] { if (!pinned()) reply->abort(); });
        auto bytes = std::make_shared<QByteArray>();
        reply->setReadBufferSize(256 * 1024 + 1);
        QObject::connect(reply, &QNetworkReply::readyRead, &app, [reply, bytes] {
            bytes->append(reply->readAll()); if (bytes->size() > 256 * 1024) reply->abort();
        });
        QObject::connect(reply, &QNetworkReply::finished, &app, [&, reply, bytes, pinned, id] {
            --active;
            if (reply->isOpen()) bytes->append(reply->readAll());
            const auto body = QJsonDocument::fromJson(*bytes).object();
            const bool ok = reply->error() == QNetworkReply::NoError && bytes->size() <= 256 * 1024 && pinned() &&
                body["ok"] == true && body["result"].isObject();
            const auto error = body["error"].toString();

            channel.respond(id, QJsonObject{{"result", ok ? body["result"].toObject() : QJsonObject{}},
                {"error", ok ? QString{} : error.isEmpty() ? QStringLiteral("节点连接失败；请核对在线状态、TLS指纹与授权。") : error.left(500)}});
            reply->deleteLater();
        });
    });
    QTimer::singleShot(5000, &app, [&] { if (!ready) app.exit(2); });
    socket->connectToServer(args[option + 1]);
    const auto code = app.exec();
    // 主事件循环退出后不再执行捕获栈变量的网络回调。
    for (auto *reply : network.findChildren<QNetworkReply *>()) {
        QObject::disconnect(reply, nullptr, &app, nullptr); reply->abort();
    }
    return code;
}
}
