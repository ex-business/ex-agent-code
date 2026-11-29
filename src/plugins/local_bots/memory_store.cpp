#include "memory_store.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>
namespace exagent::bots {
namespace {
QString path(const QString &id) {
  return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) +
         "/bots/memory/" + id + ".json";
}
bool valid(const QJsonObject &v) {
  const double revision = v["revision"].toDouble(-1);
  return v["version"] == 1 && revision >= 0 && revision < 2147483646 &&
         revision == int(revision) && v["text"].isString() &&
         v["text"].toString().size() <= 4096 &&
         !v["text"].toString().contains(QChar::Null);
}
} // namespace
QJsonObject MemoryStore::read(const QString &bot, QString *error) const {
  if (QUuid(bot).isNull()) {
    *error = QStringLiteral("Bot记忆标识无效。");
    return {};
  }
  QFile f(path(bot));
  QFileInfo info(f);
  if (!info.exists() && !info.isSymLink())
    return {{"version", 1}, {"revision", 0}, {"text", ""}};
  if (info.isSymLink() || info.canonicalFilePath() != info.absoluteFilePath() ||
      info.size() > 32768 || !f.open(QIODevice::ReadOnly)) {
    *error = QStringLiteral("Bot记忆无法读取，未降级为空记忆。");
    return {};
  }
  auto v = QJsonDocument::fromJson(f.read(32769)).object();
  if (f.error() != QFile::NoError || !valid(v)) {
    *error = QStringLiteral("Bot记忆格式损坏，原文件保留。");
    return {};
  }
  return v;
}
QJsonObject MemoryStore::save(const QString &bot, int revision,
                              const QString &text, QString *error) const {
  auto old = read(bot, error);
  if (!error->isEmpty())
    return {};
  if (revision < 0 || revision >= 2147483645 || old["revision"] != revision ||
      text.size() > 4096 || text.contains(QChar::Null)) {
    *error = QStringLiteral("记忆版本已变化或内容超过4096字符。");
    return {};
  }
  auto v = QJsonObject{{"version", 1},
                       {"revision", revision + 1},
                       {"text", text},
                       {"updatedAt", QDateTime::currentDateTimeUtc().toString(
                                         Qt::ISODateWithMs)}};
  const auto directory = QFileInfo(path(bot)).absolutePath();
  if (!QDir().mkpath(directory) ||
      QFileInfo(directory).canonicalFilePath() != directory ||
      !QFile::setPermissions(directory, QFile::ReadOwner | QFile::WriteOwner |
                                            QFile::ExeOwner)) {
    *error = QStringLiteral("无法建立私有Bot记忆目录。");
    return {};
  }
  QSaveFile f(path(bot));
  f.setDirectWriteFallback(false);
  auto bytes = QJsonDocument(v).toJson(QJsonDocument::Compact);
  // 先落盘后返回新revision，失败时保留原记忆，不能覆盖并发编辑。
  if (!f.open(QIODevice::WriteOnly) ||
      !f.setPermissions(QFile::ReadOwner | QFile::WriteOwner) ||
      f.write(bytes) != bytes.size() || !f.commit()) {
    *error = QStringLiteral("Bot记忆保存失败，原版本保留。");
    return {};
  }
  return v;
}
} // namespace exagent::bots
