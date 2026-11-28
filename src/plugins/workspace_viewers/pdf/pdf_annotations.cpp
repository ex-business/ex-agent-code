#include "pdf_annotations.h"
#include "../structured/text_change.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSet>
#include <QUuid>
#include <QtConcurrent>
#include <cmath>
namespace exagent {
#ifndef Q_OS_MACOS
QByteArray exportPdfAnnotations(const QByteArray &, const QVariantList &,
                                QString *error) {
  *error =
      QStringLiteral("此平台暂不支持导出PDF原生批注，可保存独立批注文件。");
  return {};
}
#endif
WorkspacePdfAnnotations::WorkspacePdfAnnotations(QString path, QString root,
                                                 EditorDocument *doc,
                                                 QObject *parent)
    : QObject(parent), m_path(std::move(path)), m_root(std::move(root)),
      m_doc(doc) {
  if (doc) {
    connect(doc, &EditorDocument::aboutToClose, this, [this] { delete this; });
    connect(doc, &EditorDocument::contentChanged, this, [this] {
      if (!m_mutating)
        parse();
    });
    connect(doc, &EditorDocument::stateChanged, this,
            &WorkspacePdfAnnotations::changed);
  }
  connect(&m_export, &QFutureWatcher<QVariantMap>::finished, this, [this] {
    m_exportBusy = false;
    const auto result = m_export.result();
    m_error = result.value("error").toString();
    m_exported = result.value("path").toString();
    emit changed();
  });
}
bool WorkspacePdfAnnotations::canExport() const {
#ifdef Q_OS_MACOS
  return true;
#else
  return false;
#endif
}
void WorkspacePdfAnnotations::setPdfHash(QString hash) {
  if (m_hash == hash)
    return;
  m_hash = std::move(hash);
  parse();
}
void WorkspacePdfAnnotations::setPageCount(int count) {
  if (m_pages == count)
    return;
  m_pages = qBound(0, count, 2000);
  parse();
}
void WorkspacePdfAnnotations::parse() {
  m_valid = false;
  m_annotations.clear();
  m_error.clear();
  ++m_revision;
  if (!m_doc) {
    m_error = QStringLiteral("批注文件不可安全读取，PDF仍可查看。");
    emit changed();
    return;
  }
  if (m_hash.size() != 64 || m_pages <= 0) {
    emit changed();
    return;
  }
  const auto text = m_doc->text();
  QJsonParseError parse;
  if (text.trimmed().isEmpty())
    m_object = QJsonObject{
        {"version", 1}, {"pdfSha256", m_hash}, {"annotations", QJsonArray{}}};
  else
    m_object = QJsonDocument::fromJson(text.toUtf8(), &parse).object();
  if (parse.error != QJsonParseError::NoError ||
      m_object.value("version").toInt() != 1 ||
      !m_object.value("annotations").isArray() ||
      m_object.value("pdfSha256").toString() != m_hash) {
    m_error =
        QStringLiteral("批注文件无效或对应另一个PDF版本，未覆盖原有批注。");
    emit changed();
    return;
  }
  const auto notes = m_object.value("annotations").toArray();
  QSet<QString> ids;
  if (notes.size() > 2000) {
    m_error = QStringLiteral("批注超过2000项限制。");
    emit changed();
    return;
  }
  for (const auto &entry : notes) {
    const auto note = entry.toObject();
    auto id = note["id"].toString();
    const int page = note["page"].toInt(-1), kind = note["kind"].toInt();
    const double x = note["x"].toDouble(-1), y = note["y"].toDouble(-1),
                 w = note["width"].toDouble(-1),
                 h = note["height"].toDouble(-1);
    if (id.isEmpty() || ids.contains(id) || page < 0 || page >= m_pages ||
        (kind != 1 && kind != 2) || !std::isfinite(x + y + w + h) || x < 0 ||
        y < 0 || w <= 0 || h <= 0 || x + w > 1.000001 || y + h > 1.000001 ||
        (note["text"].toString().size() > 8192 ||
         note["text"].toString().contains(QChar(0)))) {
      m_error = QStringLiteral("批注页码、区域或内容无效。");
      m_annotations.clear();
      emit changed();
      return;
    }
    ids.insert(id);
    m_annotations.append(note.toVariantMap());
  }
  m_valid = true;
  emit changed();
}
bool WorkspacePdfAnnotations::commit(QJsonObject object) {
  if (!editable())
    return false;
  auto bytes = QJsonDocument(object).toJson(QJsonDocument::Indented);
  bytes.replace("\xe2\x80\xa9", "\\u2029");
  bytes.replace("\xe2\x80\xa8", "\\u2028");
  const auto text = QString::fromUtf8(bytes);
  if (text.toUtf8().size() > 2 * 1024 * 1024) {
    m_error = QStringLiteral("批注文件超过2 MiB限制。");
    emit changed();
    return false;
  }
  m_mutating = true;
  const bool ok = applyStructuredText(m_doc, m_doc->text(), text);
  m_mutating = false;
  if (ok)
    parse();
  else {
    m_error = m_doc->error();
    emit changed();
  }
  return ok;
}
bool WorkspacePdfAnnotations::add(int page, int kind, double x, double y,
                                  double w, double h, const QString &text) {
  if (!editable() || page < 0 || page >= m_pages || (kind != 1 && kind != 2) ||
      !std::isfinite(x + y + w + h) || x < 0 || y < 0 || w <= 0 || h <= 0 ||
      x + w > 1.000001 || y + h > 1.000001 ||
      (text.size() > 8192 || text.contains(QChar(0))))
    return false;
  auto notes = m_object["annotations"].toArray();
  if (notes.size() >= 2000)
    return false;
  notes.append(QJsonObject{{"id", QUuid::createUuid().toString(QUuid::Id128)},
                           {"page", page},
                           {"kind", kind},
                           {"x", x},
                           {"y", y},
                           {"width", w},
                           {"height", h},
                           {"text", text}});
  auto object = m_object;
  object["annotations"] = notes;
  return commit(object);
}
bool WorkspacePdfAnnotations::edit(const QString &id, const QString &text,
                                   int expected) {
  if (!editable() || expected != m_revision ||
      (text.size() > 8192 || text.contains(QChar(0))))
    return false;
  auto notes = m_object["annotations"].toArray();
  for (int i = 0; i < notes.size(); ++i)
    if (notes[i].toObject()["id"] == id) {
      auto note = notes[i].toObject();
      note["text"] = text;
      notes[i] = note;
      auto object = m_object;
      object["annotations"] = notes;
      return commit(object);
    }
  return false;
}
bool WorkspacePdfAnnotations::remove(const QString &id, int expected) {
  if (!editable() || expected != m_revision)
    return false;
  auto notes = m_object["annotations"].toArray();
  for (int i = 0; i < notes.size(); ++i)
    if (notes[i].toObject()["id"] == id) {
      notes.removeAt(i);
      auto object = m_object;
      object["annotations"] = notes;
      return commit(object);
    }
  return false;
}
void WorkspacePdfAnnotations::exportCopy(const QString &relative) {
  if (!editable() || !canExport())
    return;
  const auto target = QDir::cleanPath(QDir(m_root).absoluteFilePath(relative));
  const auto parent = QFileInfo(target).absolutePath();
  if (relative.isEmpty() || QDir::isAbsolutePath(relative) ||
      !target.startsWith(m_root + '/') ||
      QFileInfo(parent).canonicalFilePath() != parent ||
      !(parent == m_root || parent.startsWith(m_root + '/')) ||
      QFileInfo(target).suffix().compare("pdf", Qt::CaseInsensitive) != 0 ||
      QFileInfo::exists(target) || QFileInfo(target).isSymLink()) {
    m_error =
        QStringLiteral("请选择工作区内不存在的PDF副本路径，不覆盖已有文件。");
    emit changed();
    return;
  }
  const auto source = m_path, root = m_root, hash = m_hash;
  const auto notes = m_annotations;
  m_error.clear();
  m_exported.clear();
  // 发布导出结果前保持占用，避免重复点击覆盖尚未交付的任务。
  m_exportBusy = true;
  m_export.setFuture(QtConcurrent::run([source, target, parent, root, hash,
                                        notes] {
    auto fail = [](QString message) { return QVariantMap{{"error", message}}; };
    QFile file(source);
    if (QFileInfo(source).canonicalFilePath() != source ||
        !source.startsWith(root + '/') || file.size() > 64 * 1024 * 1024 ||
        !file.open(QIODevice::ReadOnly))
      return fail(QStringLiteral("原PDF不可安全读取。"));
    const auto bytes = file.read(64 * 1024 * 1024 + 1);
    if (bytes.size() > 64 * 1024 * 1024 ||
        QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex() !=
            hash.toLatin1())
      return fail(QStringLiteral("原PDF已变化，已取消导出。"));
    QString error;
    const auto output = exportPdfAnnotations(bytes, notes, &error);
    if (output.isEmpty())
      return fail(error);
    if (output.size() > 128 * 1024 * 1024)
      return fail(QStringLiteral("导出PDF超过128 MiB限制。"));
    if (QFileInfo(parent).canonicalFilePath() != parent ||
        QFileInfo::exists(target) || QFileInfo(target).isSymLink())
      return fail(QStringLiteral("导出目标在处理期间发生变化。"));
    // NewOnly保证并发创建的文件也不能被覆盖；导出副本不是原PDF的保存路径。
    QFile result(target);
    if (!result.open(QIODevice::WriteOnly | QIODevice::NewOnly))
      return fail(QStringLiteral("无法创建导出副本，未覆盖已有文件。"));
    if (QFileInfo(target).canonicalFilePath() != target ||
        QFileInfo(parent).canonicalFilePath() != parent ||
        !result.setPermissions(file.permissions()))
      return fail(QStringLiteral("导出目标路径或权限发生变化，未写入内容。"));
    if (result.write(output) != output.size() || !result.flush())
      return fail(QStringLiteral("导出写入失败，部分副本保留以供检查。"));
    return QVariantMap{{"path", target}};
  }));
  emit changed();
}
} // namespace exagent
