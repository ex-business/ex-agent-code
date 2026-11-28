#pragma once
#include "notebook_kernel.h"
#include "plugins/workspace_editor/editor_document.h"
#include <QAbstractListModel>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonObject>
#include <QTimer>
#include <QtQml/qqmlregistration.h>
namespace exagent {
class NotebookCellModel final : public QAbstractListModel {
  Q_OBJECT
public:
  using QAbstractListModel::QAbstractListModel;
  int rowCount(const QModelIndex &parent = {}) const override {
    return parent.isValid() ? 0 : cells.size();
  }
  QVariant data(const QModelIndex &index, int role) const override {
    return index.isValid() && index.row() >= 0 && index.row() < cells.size() &&
                   role == Qt::UserRole
               ? cells[index.row()]
               : QVariant{};
  }
  QHash<int, QByteArray> roleNames() const override {
    return {{Qt::UserRole, "cellData"}};
  }
  void replace(QVariantList values);
  QVariantList cells;
};
class WorkspaceNotebookDocument : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_UNCREATABLE("由Notebook文件创建")
  Q_PROPERTY(exagent::EditorDocument *document READ document CONSTANT)
  Q_PROPERTY(exagent::NotebookKernel *kernel READ kernel CONSTANT)
  Q_PROPERTY(QAbstractItemModel *cells READ cells CONSTANT)
  Q_PROPERTY(int state READ state NOTIFY changed)
  Q_PROPERTY(int revision READ revision NOTIFY changed)
  Q_PROPERTY(int cellCount READ cellCount NOTIFY changed)
  Q_PROPERTY(bool editable READ editable NOTIFY changed)
  Q_PROPERTY(QString error READ error NOTIFY changed)
  Q_PROPERTY(int runningCell READ runningCell NOTIFY changed)
  Q_PROPERTY(QString runtimeText READ runtimeText NOTIFY runtimeChanged)
public:
  enum State { Idle = 0, Loading = 1, Ready = 2, Failed = 3 };
  Q_ENUM(State)
  explicit WorkspaceNotebookDocument(EditorDocument *document);
  ~WorkspaceNotebookDocument() override;
  EditorDocument *document() const { return m_doc; }
  NotebookKernel *kernel() { return m_kernel; }
  QAbstractItemModel *cells() { return &m_cells; }
  int state() const { return m_state; }
  int revision() const { return m_revision; }
  int cellCount() const { return m_cells.rowCount(); }
  bool editable() const {
    return m_state == Ready && m_kernel && !m_kernel->active() &&
           m_doc->editable() && m_doc->state() != EditorDocument::Conflict;
  }
  QString error() const { return m_error.isEmpty() ? m_doc->error() : m_error; }
  int runningCell() const { return m_runCell; }
  QString runtimeText() const { return m_runtimeText; }
  Q_INVOKABLE QString cellSource(int index) const;
  Q_INVOKABLE int cellKind(int index) const;
  Q_INVOKABLE bool editCell(int index, int kind, const QString &source,
                            int expectedRevision);
  Q_INVOKABLE bool appendCell(int kind);
  Q_INVOKABLE bool removeCell(int index);
  Q_INVOKABLE bool moveCell(int index, int direction);
  Q_INVOKABLE bool clearOutputs(int index);
  Q_INVOKABLE bool runCell(int index);
  Q_INVOKABLE QString outputJson() const;
  Q_INVOKABLE void reload();
signals:
  void changed();
  void runtimeChanged();

private:
  void parse();
  bool commit(QJsonObject object);
  EditorDocument *m_doc;
  NotebookKernel *m_kernel = nullptr;
  NotebookCellModel m_cells;
  QJsonObject m_object;
  QJsonArray m_runOutputs;
  QTimer m_delay, m_runtimeDelay;
  QFutureWatcher<QVariantMap> m_parse;
  QString m_error, m_runSource, m_runIdentity, m_runtimeText;
  QByteArray m_runFingerprint;
  int m_state = Idle, m_revision = 0, m_runCell = -1;
  quint64 m_generation = 0, m_running = 0, m_published = 0, m_run = 0;
  bool m_mutating = false;
};
} // namespace exagent
