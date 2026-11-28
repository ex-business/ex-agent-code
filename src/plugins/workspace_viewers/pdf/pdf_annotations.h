#pragma once
#include "plugins/workspace_editor/editor_document.h"
#include <QFutureWatcher>
#include <QJsonObject>
#include <QObject>
#include <QtQml/qqmlregistration.h>
namespace exagent {
QByteArray exportPdfAnnotations(const QByteArray &pdf,
                                const QVariantList &annotations,
                                QString *error);
class WorkspacePdfAnnotations : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_UNCREATABLE("由PDF文件创建")
  Q_PROPERTY(exagent::EditorDocument *document READ document CONSTANT)
  Q_PROPERTY(QString pdfHash READ pdfHash WRITE setPdfHash NOTIFY changed)
  Q_PROPERTY(int pageCount READ pageCount WRITE setPageCount NOTIFY changed)
  Q_PROPERTY(QVariantList annotations READ annotations NOTIFY changed)
  Q_PROPERTY(QString error READ error NOTIFY changed)
  Q_PROPERTY(bool editable READ editable NOTIFY changed)
  Q_PROPERTY(bool exporting READ exporting NOTIFY changed)
  Q_PROPERTY(bool canExport READ canExport CONSTANT)
  Q_PROPERTY(QString exportedPath READ exportedPath NOTIFY changed)
  Q_PROPERTY(int revision READ revision NOTIFY changed)
public:
  WorkspacePdfAnnotations(QString path, QString root, EditorDocument *document,
                          QObject *parent);
  EditorDocument *document() const { return m_doc; }
  QString pdfHash() const { return m_hash; }
  void setPdfHash(QString hash);
  int pageCount() const { return m_pages; }
  void setPageCount(int count);
  QVariantList annotations() const { return m_annotations; }
  QString error() const {
    return m_error.isEmpty() && m_doc ? m_doc->error() : m_error;
  }
  bool editable() const {
    return m_valid && m_doc && m_doc->editable() &&
           m_doc->state() != EditorDocument::Conflict && !exporting();
  }
  bool exporting() const { return m_exportBusy; }
  bool canExport() const;
  QString exportedPath() const { return m_exported; }
  int revision() const { return m_revision; }
  Q_INVOKABLE bool add(int page, int kind, double x, double y, double width,
                       double height, const QString &text);
  Q_INVOKABLE bool edit(const QString &id, const QString &text,
                        int expectedRevision);
  Q_INVOKABLE bool remove(const QString &id, int expectedRevision);
  Q_INVOKABLE void exportCopy(const QString &relativePath);
signals:
  void changed();

private:
  void parse();
  bool commit(QJsonObject object);
  QString m_path, m_root, m_hash, m_error, m_exported;
  EditorDocument *m_doc;
  QJsonObject m_object;
  QVariantList m_annotations;
  int m_pages = 0, m_revision = 0;
  bool m_valid = false, m_mutating = false, m_exportBusy = false;
  QFutureWatcher<QVariantMap> m_export;
};
} // namespace exagent
