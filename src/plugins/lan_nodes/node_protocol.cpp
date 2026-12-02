#include "node_protocol.h"
#include <QCryptographicHash>
#include <QRandomGenerator>
#include <QUrl>
#include <QUuid>
namespace exagent::lan {
bool uuid(const QString &s) { return !QUuid(s).isNull() && QUuid(s).toString(QUuid::WithoutBraces) == s; }
bool localAddress(const QHostAddress &ip) {
    if (ip.protocol() != QAbstractSocket::IPv4Protocol)
        return false;
    const auto n = ip.toIPv4Address();
    return (n >> 24) == 127 || (n >> 24) == 10 || (n >> 20) == 0xac1 || (n >> 16) == 0xc0a8 ||
           (n >> 16) == 0xa9fe;
}
bool endpoint(const QString &s) {
    const QUrl u(s, QUrl::StrictMode);
    return u.isValid() && u.scheme() == "https" && u.userInfo().isEmpty() && u.query().isEmpty() &&
           u.fragment().isEmpty() && (u.path().isEmpty() || u.path() == "/") && u.port() > 0 &&
           u.port() <= 65535 && localAddress(QHostAddress(u.host()));
}
QString secret() {
    QByteArray out;
    for (int i = 0; i < 8; ++i)
        out += QByteArray::number(QRandomGenerator::system()->generate(), 16).rightJustified(8, '0');
    return QString::fromLatin1(out);
}
QString hash(const QString &s) {
    return QString::fromLatin1(QCryptographicHash::hash(s.toUtf8(), QCryptographicHash::Sha256).toHex());
}
bool sameSecret(const QString &a, const QString &b) {
    const auto x = a.toUtf8(), y = b.toUtf8();
    unsigned v = unsigned(x.size() ^ y.size());
    for (qsizetype i = 0; i < qMin(x.size(), y.size()); ++i)
        v |= unsigned(uchar(x[i]) ^ uchar(y[i]));
    return v == 0;
}
QJsonObject publicPeer(QJsonObject p) {
    p.remove("token");
    p.remove("tokenHash");
    return p;
}
} // namespace exagent::lan
