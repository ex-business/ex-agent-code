#include "table_document.h"
#include "../structured/text_change.h"
#include "../viewer_registry.h"
#include <QFileInfo>
#include <QtConcurrent>
#include <algorithm>
#include <cmath>
namespace exagent {
QVariant EditableTableModel::data(const QModelIndex &index, int role) const {
  if (!index.isValid() || role != Qt::DisplayRole ||
      sourceRow(index.row()) < 0 || index.column() < 0 ||
      index.column() >= columns)
    return {};
  return rows[sourceRow(index.row())].toStringList().value(index.column());
}
void EditableTableModel::replace(QVariantList values) {
  beginResetModel();
  rows = std::move(values);
  columns = 0;
  order.resize(rows.size());
  for (int i = 0; i < rows.size(); ++i) {
    order[i] = i;
    columns = qMax(columns, int(rows[i].toStringList().size()));
  }
  endResetModel();
}
void EditableTableModel::reorder(QVector<int> indices) {
  if (indices.size() != rows.size())
    return;
  beginResetModel();
  order = std::move(indices);
  endResetModel();
}
WorkspaceTableDocument::WorkspaceTableDocument(EditorDocument *doc)
    : QObject(doc), m_doc(doc) {
  connect(doc, &EditorDocument::aboutToClose, this, [this] { delete this; });
  m_delay.setSingleShot(true);
  m_delay.setInterval(70);
  connect(doc, &EditorDocument::contentChanged, this, [this] {
    if (!m_mutating) {
      ++m_generation;
      m_state = Loading;
      m_delay.start();
      emit changed();
    }
  });
  connect(doc, &EditorDocument::stateChanged, this,
          &WorkspaceTableDocument::changed);
  connect(&m_delay, &QTimer::timeout, this, &WorkspaceTableDocument::parse);
  connect(&m_parse, &QFutureWatcher<QVariantMap>::finished, this, [this] {
    m_published = m_running;
    const auto result = m_parse.result();
    if (m_running != m_generation) {
      parse();
      return;
    }
    m_error = result.value("error").toString();
    m_model.replace(result.value("rows").toList());
    ++m_revision;
    m_state = m_error.isEmpty() ? Ready : Failed;
    emit changed();
  });
  connect(&m_sort, &QFutureWatcher<QVector<int>>::finished, this, [this] {
    m_sortBusy = false;
    if (m_sortRevision == m_revision && m_state == Ready) {
      m_model.reorder(m_sort.result());
      ++m_revision;
    }
    emit changed();
  });
  connect(&m_find, &QFutureWatcher<QPoint>::finished, this, [this] {
    m_findBusy = false;
    if (m_findSerial != m_findRunning) {
      if (!m_query.isEmpty())
        find(m_query);
      else
        emit found(-1, -1);
      return;
    }
    if (m_findRevision == m_revision) {
      auto p = m_find.result();
      emit found(p.y(), p.x());
    }
  });
  ++m_generation;
  parse();
}
void WorkspaceTableDocument::reload() {
  ++m_generation;
  m_state = Loading;
  emit changed();
  parse();
}
void WorkspaceTableDocument::parse() {
  if (m_running != m_published)
    return;
  m_running = m_generation;
  m_state = Loading;
  const auto source = m_doc->text().toUtf8();
  const auto extension = QFileInfo(m_doc->path()).suffix().toLower();
  emit changed();
  m_parse.setFuture(QtConcurrent::run([source, extension] {
    return makeTableViewer()->load(source, extension);
  }));
}
bool WorkspaceTableDocument::commit(QVariantList rows) {
  if (!editable() || rows.size() > 100000)
    return false;
  const auto separator =
      QFileInfo(m_doc->path()).suffix().compare("tsv", Qt::CaseInsensitive) == 0
          ? '\t'
          : ',';
  QString text;
  qsizetype cells = 0;
  for (const auto &entry : rows) {
    const auto values = entry.toStringList();
    if (values.size() > 1000 || (cells += values.size()) > 2000000) {
      m_error = QStringLiteral("表格超过单元格数量限制。");
      emit changed();
      return false;
    }
    for (int c = 0; c < values.size(); ++c) {
      if (c)
        text += separator;
      auto value = values[c];
      if (value.size() > 65536 || value.contains(QChar(0)) ||
          value.contains(QChar::ParagraphSeparator)) {
        m_error = QStringLiteral("单元格包含无效字符或超过64 Ki字符。");
        emit changed();
        return false;
      }
      if (value.contains(separator) || value.contains('"') ||
          value.contains('\n') || value.contains('\r')) {
        value.replace('"', "\"\"");
        text += '"' + value + '"';
      } else
        text += value;
    }
    text += '\n';
    if (text.size() > 8 * 1024 * 1024)
      break;
  }
  if (text.toUtf8().size() > 8 * 1024 * 1024) {
    m_error = QStringLiteral("编辑后的表格超过8 MiB保存限制。");
    emit changed();
    return false;
  }
  const auto before = m_doc->text();
  m_mutating = true;
  const bool ok = applyStructuredText(m_doc, before, text);
  m_mutating = false;
  if (ok) {
    ++m_generation;
    ++m_revision;
    m_model.replace(std::move(rows));
    m_error.clear();
  } else
    m_error = m_doc->error();
  emit changed();
  return ok;
}
bool WorkspaceTableDocument::editCell(int row, int column, const QString &input,
                                      int expected) {
  if (!editable() || expected != m_revision || column < 0 || column >= 1000 ||
      m_model.sourceRow(row) < 0) {
    m_error = QStringLiteral("表格已变化，请重新选择单元格。");
    emit changed();
    return false;
  }
  auto rows = m_model.rows;
  const auto source = m_model.sourceRow(row);
  auto values = rows[source].toStringList();
  while (values.size() <= column)
    values.append(QString{});
  auto value = input;
  value.replace("\r\n", "\n");
  value.replace('\r', '\n');
  values[column] = value;
  rows[source] = values;
  return commit(rows);
}
bool WorkspaceTableDocument::appendRow() {
  if (!editable() || m_model.rows.size() >= 100000)
    return false;
  auto rows = m_model.rows;
  QStringList cells;
  for (int i = 0; i < qMax(1, columnCount()); ++i)
    cells.append(QString{});
  rows.append(QVariant(cells));
  return commit(rows);
}
bool WorkspaceTableDocument::removeRow(int row) {
  if (!editable() || m_model.sourceRow(row) < 0)
    return false;
  auto rows = m_model.rows;
  rows.removeAt(m_model.sourceRow(row));
  return commit(rows);
}
void WorkspaceTableDocument::sortColumn(int column, int direction, int mode) {
  if (m_state != Ready || sorting() || column < 0 || column >= columnCount() ||
      (direction != 1 && direction != 2) || (mode != 1 && mode != 2))
    return;
  const auto rows = m_model.rows;
  // finished发布前继续占用任务，防止极快操作覆盖尚未交付的future。
  m_sortBusy = true;
  m_sortRevision = m_revision;
  m_sort.setFuture(QtConcurrent::run([rows, column, direction, mode] {
    QVector<int> order(rows.size());
    for (int i = 0; i < order.size(); ++i)
      order[i] = i;
    // 后台排序只发布行映射；用户明确应用前不改变文件中的行顺序。
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
      const auto left = rows[a].toStringList().value(column),
                 right = rows[b].toStringList().value(column);
      int compare = 0;
      if (mode == 2) {
        bool lok = false, rok = false;
        auto l = left.toDouble(&lok), r = right.toDouble(&rok);
        lok = lok && std::isfinite(l);
        rok = rok && std::isfinite(r);
        if (lok && rok)
          compare = l < r ? -1 : l > r ? 1 : 0;
        else if (lok != rok)
          compare = lok ? -1 : 1;
        else
          compare = QString::compare(left, right, Qt::CaseInsensitive);
      } else
        compare = QString::compare(left, right, Qt::CaseInsensitive);
      return direction == 1 ? compare < 0 : compare > 0;
    });
    return order;
  }));
  emit changed();
}
bool WorkspaceTableDocument::applySort() {
  if (!editable())
    return false;
  QVariantList rows;
  for (int i : m_model.order)
    rows.append(m_model.rows[i]);
  return commit(rows);
}
void WorkspaceTableDocument::find(const QString &query) {
  m_query = query;
  ++m_findSerial;
  if (m_findBusy)
    return;
  m_findBusy = true;
  m_findRunning = m_findSerial;
  m_findRevision = m_revision;
  const auto rows = m_model.rows;
  const auto order = m_model.order;
  m_find.setFuture(QtConcurrent::run([rows, order, query] {
    if (query.isEmpty())
      return QPoint(-1, -1);
    for (int r = 0; r < order.size(); ++r) {
      const auto values = rows[order[r]].toStringList();
      for (int c = 0; c < values.size(); ++c)
        if (values[c].contains(query, Qt::CaseInsensitive))
          return QPoint(c, r);
    }
    return QPoint(-1, -1);
  }));
}
} // namespace exagent
