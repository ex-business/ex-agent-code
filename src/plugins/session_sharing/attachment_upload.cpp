#include "attachment_upload.h"
#include "infrastructure/storage/conversation_attachment.h"
#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>
#include <QtConcurrentRun>
namespace exagent::sharing {
namespace {
constexpr qint64 Limit = 20 * 1024 * 1024;
QString digest(const QByteArray &b) {
  return QString::fromLatin1(
      QCryptographicHash::hash(b, QCryptographicHash::Sha256).toHex());
}
bool write(const QString &path, const QByteArray &b) {
  QSaveFile f(path);
  if (!f.open(QIODevice::WriteOnly))
    return false;
  f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
  return f.write(b) == b.size() && f.commit();
}
bool integer(const QJsonValue &v, qint64 max) {
  return v.isDouble() && v.toDouble() >= 0 && v.toDouble() <= max &&
         v.toDouble() == v.toInteger(-1);
}
} // namespace
AttachmentUpload::AttachmentUpload(ChatController &chat) : m_chat(chat) {
  m_root = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) +
           "/sharing/uploads";
}
QJsonObject AttachmentUpload::execute(const QString &session,
                                      const QString &device,
                                      const QString &action,
                                      const QJsonObject &p, QString *error) {
  auto fail = [&](const QString &s) {
    *error = s;
    return QJsonObject{};
  };
  const auto id = p["id"].toString();
  if (QUuid(id).isNull() || id != QUuid(id).toString(QUuid::WithoutBraces))
    return fail(QStringLiteral("上传标识无效。"));
  const QSet<QString> allowed =
      action == "begin"   ? QSet<QString>{"id", "name", "size", "digest"}
      : action == "chunk" ? QSet<QString>{"id", "offset", "data"}
                          : QSet<QString>{"id"};
  for (auto it = p.begin(); it != p.end(); ++it)
    if (!allowed.contains(it.key()))
      return fail(QStringLiteral("上传参数无效。"));
  const auto folder = m_root + '/' + digest((session + '\n' + device).toUtf8());
  const auto base = folder + '/' + id, metaPath = base + ".json",
             part = base + ".part";
  if (QFileInfo(m_root).isSymLink() || QFileInfo(folder).isSymLink() ||
      QFileInfo(metaPath).isSymLink() || QFileInfo(part).isSymLink())
    return fail(QStringLiteral("上传存储路径无效。"));
  QFile metaFile(metaPath);
  QJsonObject meta;
  if (metaFile.exists()) {
    if (!metaFile.open(QIODevice::ReadOnly) || metaFile.size() > 4096)
      return fail(QStringLiteral("上传记录无法读取。"));
    meta = QJsonDocument::fromJson(metaFile.readAll()).object();
    if (meta.isEmpty())
      return fail(QStringLiteral("上传记录损坏，原资料保留。"));
  }
  if (action == "begin") {
    const auto name = p["name"].toString();
    static const QRegularExpression hash("^[0-9a-f]{64}$"),
        bad("[\\x00-\\x1f\\x7f/\\\\]");
    if (name.trimmed().isEmpty() || name.size() > 160 ||
        bad.match(name).hasMatch() || !integer(p["size"], Limit) ||
        !hash.match(p["digest"].toString()).hasMatch())
      return fail(
          QStringLiteral("文件名、大小或摘要无效；每个附件最多20MiB。"));
    if (!meta.isEmpty()) {
      if (meta["name"] != p["name"] || meta["size"] != p["size"] ||
          meta["digest"] != p["digest"])
        return fail(QStringLiteral("同一上传标识不能更换文件。"));
    } else {
      // 保留所有分段与失败样本；达到配额时拒绝新上传，不以过期清理释放容量。
      qint64 total = 0;
      int count = 0;
      QDir root(m_root);
      for (const auto &d : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        for (const auto &f :
             QDir(root.filePath(d)).entryInfoList({"*.json"}, QDir::Files)) {
          QFile x(f.filePath());
          if (!x.open(QIODevice::ReadOnly) || x.size() > 4096)
            return fail(QStringLiteral("上传配额记录不可读取。"));
          auto v = QJsonDocument::fromJson(x.readAll()).object();
          if (!integer(v["size"], Limit))
            return fail(QStringLiteral("上传配额记录损坏。"));
          total += v["size"].toInteger();
          count++;
        }
      if (count >= 128 || total + p["size"].toInteger() > 256 * 1024 * 1024 ||
          QDir(folder).entryList({"*.json"}, QDir::Files).size() >= 16)
        return fail(QStringLiteral("上传保留配额已满，请在宿主检查。"));
      if (!QDir().mkpath(folder))
        return fail(QStringLiteral("无法创建上传目录。"));
      QFile::setPermissions(m_root, QFileDevice::ReadOwner |
                                        QFileDevice::WriteOwner |
                                        QFileDevice::ExeOwner);
      QFile::setPermissions(folder, QFileDevice::ReadOwner |
                                        QFileDevice::WriteOwner |
                                        QFileDevice::ExeOwner);
      meta = p;
      meta.insert("session", session);
      meta.insert("device", device);
      if (!write(metaPath, QJsonDocument(meta).toJson(QJsonDocument::Compact)))
        return fail(QStringLiteral("上传记录保存失败。"));
    }
  }
  if (meta.isEmpty() || meta["session"] != session ||
      meta["device"] != device || meta["id"] != id ||
      !integer(meta["size"], Limit))
    return fail(QStringLiteral("上传不存在或不属于此设备会话。"));
  QFile file(part);
  if (action == "chunk") {
    if (m_pending.contains(base) || m_results.contains(base))
      return fail(QStringLiteral("附件正在发布，不能继续写入。"));
    if (!integer(p["offset"], Limit) || !p["data"].isString() ||
        p["data"].toString().size() > 44000)
      return fail(QStringLiteral("上传分段无效。"));
    const auto encoded = p["data"].toString().toLatin1();
    const auto bytes = QByteArray::fromBase64(encoded);
    if (bytes.isEmpty() || bytes.size() > 32768 || bytes.toBase64() != encoded)
      return fail(QStringLiteral("上传分段编码无效。"));
    if (!file.open(QIODevice::ReadWrite))
      return fail(QStringLiteral("无法写入上传分段。"));
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    const auto offset = p["offset"].toInteger();
    if (offset + bytes.size() > meta["size"].toInteger() ||
        offset > file.size())
      return fail(QStringLiteral("上传位置不连续。"));
    if (offset < file.size()) {
      file.seek(offset);
      if (file.read(bytes.size()) != bytes)
        return fail(QStringLiteral("重复分段与已有内容不一致。"));
    } else if (!file.seek(offset) || file.write(bytes) != bytes.size() ||
               !file.flush())
      return fail(QStringLiteral("上传分段写入失败。"));
  } else if (action == "finish") {
    if (m_results.contains(base)) {
      const auto result = m_results[base];
      if (!result.value("error").toString().isEmpty()) {
        // 保留原分段供复核，但允许磁盘恢复后再次准备，不永久缓存临时失败。
        m_results.remove(base);
        return fail(result.value("error").toString());
      }
      const auto message = m_chat.publishSharedAttachment(
          session, "upload-" + digest((device + '\n' + id).toUtf8()), result,
          error);
      if (!error->isEmpty())
        return {};
      return {{"state", Published}, {"id", id}, {"message", message}};
    }
    if (m_pending.contains(base))
      return {{"state", Preparing}, {"id", id}};
    if (m_pending.size() >= 2)
      return fail(QStringLiteral("附件正在准备，请稍后重试。"));
    if ((QFileInfo(part).exists() ? QFileInfo(part).size() : 0) !=
        meta["size"].toInteger())
      return fail(QStringLiteral("附件尚未上传完整。"));
    const auto directory = m_chat.conversationDirectory(session);
    if (directory.isEmpty())
      return fail(QStringLiteral("会话不可用。"));
    m_pending.insert(base);
    auto *watch = new QFutureWatcher<QVariantMap>(this);
    connect(watch, &QFutureWatcher<QVariantMap>::finished, this,
            [this, base, watch] {
              m_pending.remove(base);
              if (m_results.size() >= 32)
                m_results.erase(m_results.begin());
              m_results.insert(base, watch->result());
              watch->deleteLater();
            });
    watch->setFuture(QtConcurrent::run([meta, part,
                                        directory]() -> QVariantMap {
      QFile f(part);
      QByteArray bytes;
      if (meta["size"].toInteger() > 0) {
        if (!f.open(QIODevice::ReadOnly))
          return {{"error", QStringLiteral("无法读取上传文件。")}};
        bytes = f.read(Limit + 1);
      }
      if (bytes.size() != meta["size"].toInteger() ||
          digest(bytes) != meta["digest"].toString())
        return {{"error", QStringLiteral("附件完整性校验失败。")}};
      if (QFileInfo(directory + "/attachments").isSymLink() ||
          QFileInfo(conversationImagePath(directory, meta["digest"].toString()))
              .isSymLink())
        return {{"error", QStringLiteral("附件保存路径无效。")}};
      QBuffer buffer(&bytes);
      buffer.open(QIODevice::ReadOnly);
      QImageReader reader(&buffer);
      const auto format = reader.format().toLower();
      // 共享网页可直接预览的格式才归为图片，其余保留为可下载原件。
      if (format == "png" || format == "jpeg" || format == "jpg" ||
          format == "webp" || format == "gif") {
        auto imported =
            storeConversationImage(bytes, directory, meta["name"].toString());
        if (imported.error.isEmpty()) {
          auto a = imported.attachment;
          a.insert("kind", 1);
          a.insert("size", bytes.size());
          return a;
        }
      }
      const auto stored =
          storeConversationFile(bytes, directory, meta["name"].toString());
      return stored.error.isEmpty() ? stored.attachment
                                    : QVariantMap{{"error", stored.error}};
    }));
    return {{"state", Preparing}, {"id", id}};
  } else if (action != "begin" && action != "status")
    return fail(QStringLiteral("未知上传操作。"));
  return {{"state", Receiving},
          {"id", id},
          {"offset", file.isOpen()              ? file.size()
                     : QFileInfo(part).exists() ? QFileInfo(part).size()
                                                : 0},
          {"size", meta["size"]}};
}
} // namespace exagent::sharing
