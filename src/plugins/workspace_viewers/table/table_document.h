#pragma once
#include "plugins/workspace_editor/editor_document.h"
#include <QAbstractTableModel>
#include <QFutureWatcher>
#include <QTimer>
#include <QtQml/qqmlregistration.h>
namespace exagent {
class EditableTableModel final : public QAbstractTableModel {
  Q_OBJECT
public:
  using QAbstractTableModel::QAbstractTableModel;
  int rowCount(const QModelIndex &parent = {}) const override {
    return parent.isValid() ? 0 : rows.size();
  }
  int columnCount(const QModelIndex &parent = {}) const override {
    return parent.isValid() ? 0 : columns;
  }
  QVariant data(const QModelIndex &index, int role) const override;
  void replace(QVariantList values);
  void reorder(QVector<int> indices);
  int sourceRow(int row) const {
    return row >= 0 && row < order.size() ? order[row] : -1;
  }
  QVariantList rows;
  QVector<int> order;
  int columns = 0;
};
class WorkspaceTableDocument : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_UNCREATABLE("由工作区文件创建")
  Q_PROPERTY(exagent::EditorDocument *document READ document CONSTANT)
  Q_PROPERTY(QAbstractItemModel *table READ table CONSTANT)
  Q_PROPERTY(int state READ state NOTIFY changed)
  Q_PROPERTY(int revision READ revision NOTIFY changed)
  Q_PROPERTY(int rowCount READ rowCount NOTIFY changed)
  Q_PROPERTY(int columnCount READ columnCount NOTIFY changed)
  Q_PROPERTY(bool sorting READ sorting NOTIFY changed)
  Q_PROPERTY(bool editable READ editable NOTIFY changed)
  Q_PROPERTY(QString error READ error NOTIFY changed)
public:
  enum State { Idle = 0, Loading = 1, Ready = 2, Failed = 3 };
  Q_ENUM(State)
  explicit WorkspaceTableDocument(EditorDocument *document);
  EditorDocument *document() const { return m_doc; }
  QAbstractItemModel *table() { return &m_model; }
  int state() const { return m_state; }
  int revision() const { return m_revision; }
  int rowCount() const { return m_model.rowCount(); }
  int columnCount() const { return m_model.columnCount(); }
  bool sorting() const { return m_sortBusy; }
  bool editable() const {
    return m_state == Ready && !sorting() && m_doc->editable() &&
           m_doc->state() != EditorDocument::Conflict;
  }
  QString error() const { return m_error.isEmpty() ? m_doc->error() : m_error; }
  Q_INVOKABLE QString cellValue(int row, int column) const {
    return m_model.data(m_model.index(row, column), Qt::DisplayRole).toString();
  }
  Q_INVOKABLE bool editCell(int row, int column, const QString &value,
                            int expectedRevision);
  Q_INVOKABLE bool appendRow();
  Q_INVOKABLE bool removeRow(int row);
  Q_INVOKABLE void sortColumn(int column, int direction, int mode);
  Q_INVOKABLE bool applySort();
  Q_INVOKABLE void find(const QString &query);
  Q_INVOKABLE void clearError() {
    m_error.clear();
    emit changed();
  }
  Q_INVOKABLE void reload();
signals:
  void changed();
  void found(int row, int column);

private:
  bool commit(QVariantList rows);
  void parse();
  EditorDocument *m_doc;
  EditableTableModel m_model;
  QTimer m_delay;
  QFutureWatcher<QVariantMap> m_parse;
  QFutureWatcher<QVector<int>> m_sort;
  QFutureWatcher<QPoint> m_find;
  QString m_error, m_query;
  quint64 m_generation = 0, m_running = 0, m_published = 0, m_findSerial = 0,
          m_findRunning = 0;
  int m_state = Idle, m_revision = 0, m_sortRevision = 0, m_findRevision = 0;
  bool m_mutating = false, m_sortBusy = false, m_findBusy = false;
};
} // namespace exagent
