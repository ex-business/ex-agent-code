#include "connection.h"
#include <QCryptographicHash>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
namespace exagent::acp {
bool validate(const QJsonObject &c, QString *error, bool inspectExecutable) {
  const auto file = QFileInfo(c["program"].toString());
  if (c["version"] != 1 || !c["arguments"].isArray() || c["arguments"].toArray().size() > 64 ||
      !file.isAbsolute() || (inspectExecutable && (!file.isFile() || !file.isExecutable())) || file.filePath().size() > 4096 ||
      !c["mode"].isString() || !c["readOnlyMode"].isString() ||
      c["mode"].toString().size() > 128 || c["readOnlyMode"].toString().size() > 128) {
    *error = QStringLiteral("ACP连接程序、参数或模式配置无效。"); return false;
  }
  for (auto value : c["arguments"].toArray())
    if (!value.isString() || value.toString().size() > 4096 || value.toString().contains(QChar::Null)) {
      *error = QStringLiteral("ACP参数须为不含空字符的字符串数组。"); return false;
    }
  if (QJsonDocument(c).toJson(QJsonDocument::Compact).size() > 32768) {
    *error = QStringLiteral("ACP连接配置超过32KiB。"); return false;
  }
  for (auto i=c.begin(); i!=c.end(); ++i)
    if (!QStringList{"version","program","arguments","mode","readOnlyMode"}.contains(i.key())) {
      *error = QStringLiteral("ACP连接包含未知配置项。"); return false;
    }
  return true;
}
QString identity(const QJsonObject &connection) {
  return QStringLiteral("acp-") + QString::fromLatin1(QCryptographicHash::hash(
      QJsonDocument(connection).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256).toHex());
}
}
