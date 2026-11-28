#include "package.h"
#include "plugins/plugin_lifecycle/manifest.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>
namespace exagent::plugins {
namespace {
QString sha(QByteArray data) {
  return QString::fromLatin1(
      QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}
QByteArray read(const QString &root, const QString &relative,
                const QString &expected, QString *error) {
  QString path = root;
  for (auto part : relative.split('/')) {
    path += '/' + part;
    if (QFileInfo(path).isSymLink()) {
      *error = QStringLiteral("插件资源不允许符号链接。");
      return {};
    }
  }
  QFile file(path);
  const QFileInfo info(path);
  if (!info.isFile() || info.canonicalFilePath() != path ||
      info.size() > 2 * 1024 * 1024 || !file.open(QIODevice::ReadOnly)) {
    *error = QStringLiteral("插件资源缺失、越界或超过2MiB：") + relative;
    return {};
  }
  auto data = file.read(2 * 1024 * 1024 + 1);
  if (file.error() != QFile::NoError || sha(data) != expected) {
    *error = QStringLiteral("插件资源摘要不匹配：") + relative;
    return {};
  }
  return data;
}
} // namespace
QString manifestHash(const QJsonObject &manifest) {
  return sha(QJsonDocument(manifest).toJson(QJsonDocument::Compact));
}
QString packageDirectory(const QString &hash) {
  return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) +
         "/plugins/packages/" + hash;
}
QByteArray packageFile(const QJsonObject &m, const QString &path,
                       QString *error) {
  if (!m["files"].toObject().contains(path)) {
    *error = QStringLiteral("资源未在当前插件清单内。");
    return {};
  }
  auto root = packageDirectory(manifestHash(m));
  if (QFileInfo(root).isSymLink() ||
      QFileInfo(root).canonicalFilePath() != root) {
    *error = QStringLiteral("已冻结插件目录不可用。");
    return {};
  }
  return read(root, path, m["files"].toObject()[path].toString(), error);
}
bool packageAvailable(const QJsonObject &m, QString *error) {
  if (m["execution"].toInt() != Code)
    return true;
  auto snapshot = readManifest(packageDirectory(manifestHash(m)), error);
  if (snapshot.isEmpty() || manifestHash(snapshot) != manifestHash(m)) {
    if (error->isEmpty())
      *error = QStringLiteral("冻结清单与当前版本不一致。");
    return false;
  }
  qint64 total = 0;
  const auto files = m["files"].toObject();
  for (auto i = files.begin(); i != files.end(); ++i) {
    auto data = packageFile(m, i.key(), error);
    if (!error->isEmpty())
      return false;
    total += data.size();
    if (total > 8 * 1024 * 1024) {
      *error = QStringLiteral("插件资源超过8MiB。");
      return false;
    }
  }
  return true;
}
bool freezePackage(const QString &source, const QJsonObject &m,
                   QString *error) {
  if (m["execution"].toInt() != Code)
    return true;
  auto root = QFileInfo(source).canonicalFilePath();
  if (root.isEmpty() || !QFileInfo(source).isAbsolute() ||
      QFileInfo(source).isSymLink()) {
    *error = QStringLiteral("插件源目录无效。");
    return false;
  }
  const auto destination = packageDirectory(manifestHash(m));
  if (QFileInfo::exists(destination))
    return packageAvailable(m, error);
  const auto parent = QFileInfo(destination).absolutePath();
  if (QFileInfo(parent).isSymLink() || !QDir().mkpath(parent) ||
      QFileInfo(parent).canonicalFilePath() != parent ||
      !QFile::setPermissions(parent, QFile::ReadOwner | QFile::WriteOwner |
                                         QFile::ExeOwner)) {
    *error = QStringLiteral("无法创建私有插件存储。");
    return false;
  }
  auto staging = parent + "/incoming-" +
                 QUuid::createUuid().toString(QUuid::WithoutBraces);
  if (!QDir().mkpath(staging) ||
      !QFile::setPermissions(staging, QFile::ReadOwner | QFile::WriteOwner |
                                          QFile::ExeOwner)) {
    *error = QStringLiteral("无法建立插件冻结目录。");
    return false;
  }
  const auto files = m["files"].toObject();
  qint64 total = 0;
  for (auto i = files.begin(); i != files.end(); ++i) {
    auto data = read(root, i.key(), i.value().toString(), error);
    if (!error->isEmpty())
      return false;
    total += data.size();
    if (i.key() == m["worker"].toString() &&
        QString::fromUtf8(data).toUtf8() != data) {
      *error = QStringLiteral("worker脚本须为有效UTF-8。");
      return false;
    }
    if (total > 8 * 1024 * 1024 ||
        (i.key() == m["worker"].toString() && data.size() > 256 * 1024)) {
      *error = QStringLiteral("插件资源总量或worker脚本超过限制。");
      return false;
    }
    auto path = staging + '/' + i.key();
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
      *error = QStringLiteral("无法保存插件资源目录。");
      return false;
    }
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly) ||
        !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner) ||
        file.write(data) != data.size() || !file.commit()) {
      *error = QStringLiteral("插件资源保存失败，已保留候选数据。");
      return false;
    }
  }
  QSaveFile meta(staging + "/ex-plugin.json");
  meta.setDirectWriteFallback(false);
  auto bytes = QJsonDocument(m).toJson(QJsonDocument::Compact);
  if (!meta.open(QIODevice::WriteOnly) ||
      !meta.setPermissions(QFile::ReadOwner | QFile::WriteOwner) ||
      meta.write(bytes) != bytes.size() || !meta.commit()) {
    *error = QStringLiteral("冻结清单保存失败，候选数据保留。");
    return false;
  }
  if (!QDir().rename(staging, destination)) {
    *error = QStringLiteral("插件冻结版本提交失败，候选内容已保留。");
    return false;
  }
  return packageAvailable(m, error);
}
} // namespace exagent::plugins
