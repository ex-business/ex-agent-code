#include "conversation_attachment.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QUrl>
namespace exagent {
ImageImport storeConversationFile(const QByteArray &bytes,
                                  const QString &directory,
                                  const QString &name) {
  if (bytes.size() > 20 * 1024 * 1024)
    return {{}, QStringLiteral("附件超过20MiB。")};
  const auto hash = QString::fromLatin1(
      QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
  const auto path = conversationImagePath(directory, hash);
  if (QFileInfo(directory + "/attachments").isSymLink() ||
      QFileInfo(path).isSymLink() || !QDir().mkpath(directory + "/attachments"))
    return {{}, QStringLiteral("附件保存路径无效。")};
  QSaveFile file(path);
  if (!file.open(QIODevice::WriteOnly))
    return {{}, QStringLiteral("附件无法保存。")};
  file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
  if (file.write(bytes) != bytes.size() || !file.commit())
    return {{}, QStringLiteral("附件保存失败。")};
  return {{{"kind", 2},
           {"asset", hash},
           {"name", name},
           {"size", bytes.size()},
           {"url", QUrl::fromLocalFile(path).toString()}},
          {}};
}
ImageImport importConversationAttachment(const QString &source,
                                         const QString &directory,
                                         const QVariantMap &attachment) {
  if (attachment.value("kind", 1).toInt() != 2)
    return importConversationImage(source, directory,
                                   attachment.value("name").toString());
  QFile file(source);
  if (!QFileInfo(source).isFile() || !file.open(QIODevice::ReadOnly) ||
      file.size() > 20 * 1024 * 1024)
    return {{}, QStringLiteral("附件无法读取或超过20MiB。")};
  const auto bytes = file.read(20 * 1024 * 1024 + 1);
  if (bytes.size() != file.size())
    return {{}, QStringLiteral("读取期间附件大小发生变化。")};
  // 已持久化的摘要必须与原件一致，避免转移被替换或损坏的文件。
  const auto asset = attachment.value("asset").toString();
  if (!asset.isEmpty() &&
      asset != QString::fromLatin1(
                   QCryptographicHash::hash(bytes, QCryptographicHash::Sha256)
                       .toHex()))
    return {{}, QStringLiteral("附件完整性校验失败。")};
  return storeConversationFile(bytes, directory,
                               attachment.value("name").toString());
}
} // namespace exagent
