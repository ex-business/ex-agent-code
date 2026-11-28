#include "journal.h"
#include "protocol.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>
namespace exagent::mesh {
Journal::Journal() {
  m_root = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) +
           "/network-workers";
  if (QFileInfo(m_root).isSymLink() || !QDir().mkpath(m_root) ||
      !QFile::setPermissions(m_root, QFile::ReadOwner | QFile::WriteOwner |
                                         QFile::ExeOwner)) {
    m_error = QStringLiteral("网络协作存储目录不可安全写入。");
    return;
  }
  for (auto name : {"jobs", "receipts", "jobs/archive", "receipts/archive"}) {
    auto p = m_root + '/' + name;
    if (QFileInfo(p).isSymLink() || !QDir().mkpath(p) ||
        !QFile::setPermissions(p, QFile::ReadOwner | QFile::WriteOwner |
                                      QFile::ExeOwner)) {
      m_error = QStringLiteral("网络协作日志目录不可安全写入。");
      return;
    }
  }
  m_lock = std::make_unique<QLockFile>(m_root + "/registry.lock");
  m_lock->setStaleLockTime(0);
  if (!m_lock->tryLock(0)) {
    m_lock.reset();
    m_error = QStringLiteral("此配置的网络协作正在另一实例中使用。");
  }
  if (QFileInfo::exists(m_root + "/registry.json") &&
      configuration().value("version").toDouble(-1) != 1) {
    m_lock.reset();
    m_error = QStringLiteral("网络协作配置损坏，未覆盖原配置。");
  }
}
QJsonObject Journal::read(const QString &path) {
  QFile file(path);
  if (QFileInfo(path).isSymLink() || !file.open(QIODevice::ReadOnly) ||
      file.size() > 512 * 1024)
    return {};
  auto bytes = file.read(512 * 1024 + 1);
  QJsonParseError error;
  auto doc = QJsonDocument::fromJson(bytes, &error);
  return error.error == QJsonParseError::NoError && doc.isObject()
             ? doc.object()
             : QJsonObject{};
}
QJsonObject Journal::configuration() const {
  return read(m_root + "/registry.json");
}
QJsonObject Journal::loadSnapshot(const QString &root) {
  QJsonObject snapshot;
  for (auto kind : {"jobs", "receipts"}) {
    QJsonArray values;
    auto directory = root + '/' + kind;
    auto entries =
        QDir(directory).entryList({"*.json"}, QDir::Files, QDir::Name);
    if (entries.size() > 128)
      return {
          {"error", QStringLiteral("网络协作活动日志超过128项，未启动派发。")}};
    for (const auto &name : entries) {
      auto data = read(directory + '/' + name);
      if (data.isEmpty() || !uuid(data["id"].toString()) ||
          name != data["id"].toString() + ".json")
        return {{"error",
                 QStringLiteral("网络协作日志损坏，已保留文件并停止派发。")}};
      values.append(data);
    }
    snapshot[kind] = values;
  }
  return snapshot;
}
QJsonObject Journal::get(const QString &kind, const QString &id) const {
  if ((kind != "jobs" && kind != "receipts") || !uuid(id))
    return {};
  auto path = m_root + '/' + kind + '/' + id + ".json";
  if (!QFileInfo::exists(path) && !QFileInfo(path).isSymLink())
    path = m_root + '/' + kind + "/archive/" + id + ".json";
  if (!QFileInfo::exists(path) && !QFileInfo(path).isSymLink())
    return {};
  auto result = read(path);
  return result.isEmpty()
             ? QJsonObject{{"storageError",
                            QStringLiteral(
                                "协作日志无法安全读取，拒绝覆盖或重新执行。")}}
             : result;
}
bool Journal::write(const QString &path, const QJsonObject &data, int limit) {
  if (!ready())
    return false;
  auto bytes = QJsonDocument(data).toJson(QJsonDocument::Compact);
  if (bytes.size() > limit || QFileInfo(path).isSymLink()) {
    m_error = QStringLiteral("网络协作日志无效或超过容量，原数据保留。");
    return false;
  }
  QSaveFile file(path);
  file.setDirectWriteFallback(false);
  if (!file.open(QIODevice::WriteOnly) ||
      !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner) ||
      file.write(bytes) != bytes.size() || !file.commit()) {
    m_error = QStringLiteral("网络协作日志保存失败，原数据保留。");
    return false;
  }
  m_error.clear();
  return true;
}
bool Journal::put(const QString &kind, const QJsonObject &data) {
  if ((kind != "jobs" && kind != "receipts") || !uuid(data["id"].toString()))
    return false;
  const auto path = m_root + '/' + kind + '/' + data["id"].toString() + ".json";
  if (!QFile::exists(path) &&
      QDir(m_root + '/' + kind).entryList({"*.json"}, QDir::Files).size() >=
          128) {
    m_error =
        QStringLiteral("活动协作日志已达128项，请先归档已确认完成的记录。");
    return false;
  }
  if (QFile::exists(path) && read(path).isEmpty()) {
    m_error = QStringLiteral("协作日志损坏，拒绝覆盖。");
    return false;
  }
  return write(path, data, 512 * 1024);
}
bool Journal::configure(const QJsonObject &o) {
  return write(m_root + "/registry.json", o, 512 * 1024);
}
bool Journal::archive(const QString &kind, const QString &id) {
  if (!ready() || (kind != "jobs" && kind != "receipts") || !uuid(id))
    return false;
  auto from = m_root + '/' + kind + '/' + id + ".json",
       to = m_root + '/' + kind + "/archive/" + id + ".json";
  if (QFileInfo(from).isSymLink() || QFileInfo(to).isSymLink() ||
      QFile::exists(to))
    return false;
  return QDir().rename(from, to);
}
} // namespace exagent::mesh
