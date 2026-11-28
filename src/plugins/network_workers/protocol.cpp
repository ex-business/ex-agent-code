#include "protocol.h"
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QSet>
#include <QUuid>
namespace exagent::mesh {
bool uuid(const QString &s) {
  return !QUuid(s).isNull() && QUuid(s).toString(QUuid::WithoutBraces) == s;
}
bool agentKind(const QString &s) {
  return s == "codex" || s == "openai" || s == "pi" || s == "claude";
}
QString digest(const QJsonObject &o) {
  return QString::fromLatin1(
      QCryptographicHash::hash(QJsonDocument(o).toJson(QJsonDocument::Compact),
                               QCryptographicHash::Sha256)
          .toHex());
}
bool validRequest(const QJsonObject &o, QString *error) {
  const QSet<QString> fields{
      "version",    "task",   "dispatch", "ownerHost", "ownerSession",
      "targetHost", "worker", "token",    "agent",     "text"};
  const auto keys = o.keys();
  if (QSet<QString>(keys.begin(), keys.end()) != fields) {
    *error = QStringLiteral("网络任务包含缺失或未定义字段。");
    return false;
  }
  if (!o["version"].isDouble() || o["version"].toDouble() != 1) {
    *error = QStringLiteral("网络任务协议版本无效。");
    return false;
  }
  for (auto key :
       {"task", "dispatch", "ownerHost", "targetHost", "worker", "token"})
    if (!uuid(o[key].toString())) {
      *error = QStringLiteral("网络任务标识无效。");
      return false;
    }
  const auto text = o["text"].toString();
  if (!agentKind(o["agent"].toString()) ||
      o["ownerSession"].toString().isEmpty() ||
      o["ownerSession"].toString().size() > 128 || text.trimmed().isEmpty() ||
      text.size() > 8192 || text.contains(QChar::Null) ||
      QJsonDocument(o).toJson(QJsonDocument::Compact).size() > 65536) {
    *error = QStringLiteral("网络任务类型或正文超过限制。");
    return false;
  }
  return true;
}
QJsonObject publicJob(QJsonObject o) {
  const auto request = o["envelope"].toObject();
  if (!request.isEmpty())
    for (auto key : {"text", "agent", "ownerHost", "ownerSession"})
      o[key] = request[key];
  o.remove("envelope");
  o.remove("token");
  o.remove("fingerprint");
  return o;
}
} // namespace exagent::mesh
