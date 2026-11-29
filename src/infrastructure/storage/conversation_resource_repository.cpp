#include "conversation_resource_repository.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QImageReader>
#include <QUrl>

namespace exagent {
namespace {
QJsonDocument readDocument(const QString &path, const QString &root, QString *error)
{
    QFile file(path);
    // 只读取会话资源目录内的普通文件，避免清单或符号链接越过本地资源边界。
    const auto canonicalRoot = QFileInfo(root).canonicalFilePath();
    const auto canonicalFile = QFileInfo(path).canonicalFilePath();
    if (canonicalRoot.isEmpty() || !canonicalFile.startsWith(canonicalRoot + '/')
        || file.size() > 8 * 1024 * 1024 || !file.open(QIODevice::ReadOnly)) {
        *error = QStringLiteral("无法读取会话资源：%1").arg(QFileInfo(path).fileName());
        return {};
    }
    QJsonParseError parse;
    const auto document = QJsonDocument::fromJson(file.readAll(), &parse);
    if (parse.error != QJsonParseError::NoError) *error = QStringLiteral("会话资源 JSON 格式不正确：%1").arg(QFileInfo(path).fileName());
    return document;
}
}
QString ConversationResourceRepository::rootPath() const
{
#ifdef Q_OS_MACOS
    // 随包会话是只读展示资源；新建聊天和草稿仍由 SessionRepository 写入用户目录。
    const QDir resources(QCoreApplication::applicationDirPath() + "/../Resources/conversations");
    if (resources.exists("navigation.json")) return resources.absolutePath();
#endif
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/conversations";
}
ConversationResource ConversationResourceRepository::manifest(const QString &id, QString *error) const
{
    static const QRegularExpression safeId("^[A-Za-z0-9_-]+$");
    if (!safeId.match(id).hasMatch()) { *error = QStringLiteral("会话资源标识不合法。"); return {}; }
    const auto document = readDocument(rootPath() + '/' + id + "/manifest.json", rootPath(), error);
    if (!error->isEmpty()) return {};
    const auto object = document.object();
    const int count = object.value("messageCount").toInt(-1);
    const int pages = object.value("pageCount").toInt(-1);
    if (!document.isObject() || object.value("schemaVersion").toInt() != 1 || object.value("id").toString() != id
        || object.value("title").toString().isEmpty() || count <= 0 || count > 1000000
        || object.value("pageSize").toInt() != 30 || pages != (count + 29) / 30) {
        *error = QStringLiteral("会话资源清单不完整或版本不支持。"); return {};
    }
    const int activityStatus = object.value("activityStatus").toInt(0);
    if (activityStatus < 0 || activityStatus > 3) { *error = QStringLiteral("会话活动状态不合法。"); return {}; }
    return {id, object.value("title").toString(), count, pages, object.value("changeSummary").toObject().toVariantMap(), activityStatus, object.value("source").toObject().toVariantMap()};
}
QVariantList ConversationResourceRepository::navigation(QString *errorOut) const
{
    QString error;
    const auto document = readDocument(rootPath() + "/navigation.json", rootPath(), &error);
    if (!error.isEmpty() || document.object().value("schemaVersion").toInt() != 1
        || !document.object().value("entries").isArray()) {
        if (errorOut) *errorOut = error.isEmpty() ? QStringLiteral("历史导航格式不正确。") : error;
        return {};
    }
    return document.object().value("entries").toArray().toVariantList();
}
QVariantMap ConversationResourceRepository::navigationInfo() const
{
    QString error;
    const auto document = readDocument(rootPath() + "/navigation.json", rootPath(), &error);
    return error.isEmpty() ? document.object().value("appearance").toObject().toVariantMap() : QVariantMap{};
}

QVariantList ConversationResourceRepository::list() const
{
    QVariantList result;
    for (const auto &directory : QDir(rootPath()).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        QString error;
        const auto entry = manifest(directory, &error);
        if (error.isEmpty()) result.append(QVariantMap{{"id", entry.id}, {"title", entry.title}, {"messageCount", entry.messageCount}});
    }
    return result;
}
QList<ChatMessage> ConversationResourceRepository::page(const ConversationResource &resource, int number, QString *error, bool requireAllAttachments) const
{
    if (number < 0 || number >= resource.pageCount) { *error = QStringLiteral("会话资源分页超出范围。"); return {}; }
    const auto path = rootPath() + '/' + resource.id + QString("/messages/%1.json").arg(number, 6, 10, QChar('0'));
    const auto document = readDocument(path, rootPath(), error);
    if (!error->isEmpty()) return {};
    const auto array = document.array();
    const int expected = qMin(30, resource.messageCount - number * 30);
    if (!document.isArray() || array.size() != expected) { *error = QStringLiteral("会话资源分页条数不正确。"); return {}; }
    QList<ChatMessage> result;
    for (const auto &value : array) {
        const auto object = value.toObject();
        const int role = object.value("role").toInt(-1);
        const int status = object.value("status").toInt(-1);
        if (role < 1 || role > 4 || status < 0 || status > 3 || object.value("id").toString().isEmpty()
            || !object.value("content").isString()) { *error = QStringLiteral("会话资源包含未知消息类型或状态。"); return {}; }
        ChatMessage message;
        message.id = object.value("id").toString();
        message.role = static_cast<MessageRole>(role);
        message.status = static_cast<MessageStatus>(status);
        message.content = object.value("content").toString();
        message.originalContent = object.value("originalContent").toString();
        // 仅清理导出资源特有的包裹格式；真实聊天仍按字面文本处理。
        if (message.role == MessageRole::User && resource.source.value("kind").toString() == QStringLiteral("codex") && message.content.trimmed().startsWith("**") && message.content.trimmed().endsWith("&#x20;**")) {
            if (message.originalContent.isNull()) message.originalContent = message.content;
            const auto display = message.content.trimmed();
            message.content = display.mid(2, display.size() - 10);
        }
        message.title = object.value("title").toString();
        message.files = object.value("files").toArray().toVariantList();
        message.activity = object.value("activity").toObject().toVariantMap();
        message.expanded = object.value("expanded").toBool();
        const auto attachmentRoot = QFileInfo(rootPath() + '/' + resource.id).canonicalFilePath();
        for (const auto &entry : object.value("attachments").toArray()) {
            if (message.attachments.size() >= 20) break;
            auto attachment = entry.toObject().toVariantMap();
            const auto imagePath = QFileInfo(attachmentRoot + '/' + attachment.value("path").toString()).canonicalFilePath();
            // 图片只能来自同一会话目录；限制尺寸，缩略图不解码任意大文件。
            if (imagePath.isEmpty() || !imagePath.startsWith(attachmentRoot + '/') || QFileInfo(imagePath).size() > 20 * 1024 * 1024) continue;
            if (attachment.value("kind", 1).toInt() == 2) {
                // 普通文件只展示附件元数据，读取与转移时另行校验原始字节。
                if (!QFileInfo(imagePath).isFile()) continue;
                attachment.insert("url", QUrl::fromLocalFile(imagePath).toString());
                attachment.insert("size", QFileInfo(imagePath).size());
                if (attachment.value("name").toString().isEmpty()) attachment.insert("name", QFileInfo(imagePath).fileName());
                message.attachments.append(attachment);
                continue;
            }
            QImageReader reader(imagePath);
            const auto size = reader.size();
            if (!reader.canRead() || !size.isValid() || size.width() > 16384 || size.height() > 16384
                || qint64(size.width()) * size.height() > 32 * 1024 * 1024) continue;
            attachment.insert("url", QUrl::fromLocalFile(imagePath).toString());
            attachment.insert("width", size.width()); attachment.insert("height", size.height());
            if (attachment.value("name").toString().isEmpty()) attachment.insert("name", QFileInfo(imagePath).fileName());
            message.attachments.append(attachment);
        }
        // 预览允许略过不可读缩略图，持久化迁移必须完整，不能把缺图的副本发布为成功。
        if (requireAllAttachments && message.attachments.size() != object.value("attachments").toArray().size()) {
            *error = QStringLiteral("消息 %1 的图片缺失、超限或无法读取。").arg(message.id);
            return {};
        }
        message.readTimestamp(object.value("createdAt").toString());
        result.append(message);
    }
    return result;
}
}
