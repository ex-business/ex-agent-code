#pragma once
#include "node_store.h"
#include "plugins/mobile_gateway/http_server.h"
#include "plugins/workbench_control/control_host.h"
#include "application/services/local_service_process.h"
#include <QProcess>
#include <QTimer>
#include <QUdpSocket>
namespace exagent::lan {
class Service final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap status READ status NOTIFY changed)
    Q_PROPERTY(QVariantList peers READ peers NOTIFY changed)
    Q_PROPERTY(QVariantList messages READ messages NOTIFY changed)
    Q_PROPERTY(QVariantList discovered READ discovered NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
  public:
    using Callback = std::function<void(QJsonObject, QString)>;
    explicit Service(control::Host &);
    ~Service() override;
    QVariantMap status() const;
    QVariantList peers() const;
    QVariantList messages() const;
    QVariantList discovered() const;
    QString error() const { return m_error; }
    QString disableReason() const;
    QJsonObject peer(const QString &) const;
    Q_INVOKABLE QVariantMap operate(const QString &, const QVariantMap &params = {});
    void call(const QString &, const QString &, const QJsonObject &, Callback);
  signals:
    void changed();

  private:
    QJsonObject execute(const QString &, const QJsonObject &, QString *);
    mobile::Response serve(const mobile::Request &);
    void request(const QJsonObject &, const QString &, const QJsonObject &, Callback);
    bool save(QJsonObject, QString *);
    bool putPeer(QJsonObject, QString *);
    bool acceptMessage(const QString &, QJsonObject, int, QString *);
    bool acceptMessages(const QString &, const QJsonArray &, int, QString *);
    void beginHost(const QJsonObject &);
    void listenDiscovery();
    void discover();
    void pump();
    void syncPeer(const QJsonObject &);
    void setError(QString);
    bool setEnabled(int, QString *);
    bool m_enabled = true;
    bool m_closing = false;
    control::Host &m_host;
    Store m_store;
    QJsonObject m_data;
    mobile::HttpServer m_server;
    std::unique_ptr<LocalServiceProcess> m_http;
    struct PendingRequest { QJsonObject params; Callback done; };
    QList<PendingRequest> m_waiting;
    QHash<QString, Callback> m_callbacks;
    void ensureHttp();
    void drainHttp();
    void failHttp(const QString &);
    QProcess m_certificate;
    QUdpSocket m_listener, m_search;
    QTimer m_timer;
    QJsonObject m_start;
    QString m_node, m_name, m_pin, m_error, m_generation;
    QHash<QString, QString> m_peerErrors;
    int m_state = 0;
    QHash<QString, QJsonObject> m_offers, m_found;
    QHash<QString, qint64> m_seen;
    QHash<QString, qint64> m_grace;
    QSet<QString> m_busy;
    qint64 m_discoveryWindow = 0;
    int m_discoveryReplies = 0, m_requests = 0, m_peerCursor = 0;
};
} // namespace exagent::lan
