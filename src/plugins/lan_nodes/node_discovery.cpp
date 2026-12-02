#include "node_protocol.h"
#include "node_service.h"
#include <QDateTime>
#include <QJsonDocument>
namespace exagent::lan {
namespace {
const QHostAddress group("239.255.73.74");
constexpr quint16 port = 45992;
} // namespace
void Service::listenDiscovery() {
    m_listener.close();
    if (!m_listener.bind(QHostAddress::AnyIPv4, port,
                         QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint) ||
        !m_listener.joinMulticastGroup(group)) {
        setError(QStringLiteral("节点服务已启动，但局域网发现不可用；仍可通过邀请直接加入。"));
        return;
    }
    m_listener.setSocketOption(QAbstractSocket::MulticastTtlOption, 1);
    disconnect(&m_listener, &QUdpSocket::readyRead, this, nullptr);
    connect(&m_listener, &QUdpSocket::readyRead, this, [this] {
        int budget = 64;
        while (m_listener.hasPendingDatagrams() && budget-- > 0) {
            QHostAddress source;
            quint16 sourcePort;
            QByteArray bytes(2048, Qt::Uninitialized);
            const auto n = m_listener.readDatagram(bytes.data(), bytes.size(), &source, &sourcePort);
            if (m_state != Hosting || n <= 0 || n > 1024 || !localAddress(source))
                continue;
            const auto p = QJsonDocument::fromJson(bytes.left(n)).object();
            if (p["protocol"] != "pini-lan/1" || p["type"] != "discover")
                continue;
            const auto time = QDateTime::currentMSecsSinceEpoch();
            if (time - m_discoveryWindow >= 1000) {
                m_discoveryWindow = time;
                m_discoveryReplies = 0;
            }
            if (++m_discoveryReplies > 8)
                continue;
            const QJsonObject result{
                {"protocol", "pini-lan/1"},    {"type", "offer"}, {"node", m_node}, {"name", m_name},
                {"origin", m_server.origin()}, {"pin", m_pin}};
            m_listener.writeDatagram(QJsonDocument(result).toJson(QJsonDocument::Compact), source,
                                     sourcePort);
        }
    });
}
void Service::discover() {
    if (m_search.state() == QAbstractSocket::UnconnectedState &&
        !m_search.bind(QHostAddress(QHostAddress::AnyIPv4), quint16(0))) {
        setError(QStringLiteral("无法启动局域网发现。"));
        return;
    }
    m_search.setSocketOption(QAbstractSocket::MulticastTtlOption, 1);
    const auto bytes = QJsonDocument(QJsonObject{{"protocol", "pini-lan/1"}, {"type", "discover"}})
                           .toJson(QJsonDocument::Compact);
    m_search.writeDatagram(bytes, group, port);
    emit changed();
}
} // namespace exagent::lan
