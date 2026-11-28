#include "notebook_document.h"
#include "../structured/text_change.h"
#include "../viewer_registry.h"
#include <QCryptographicHash>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>
#include <QUuid>
#include <QtConcurrent>
namespace exagent {
namespace {
QString sourceOf(const QJsonValue &value) {
  if (value.isString())
    return value.toString();
  QString result;
  for (const auto &line : value.toArray())
    result += line.toString();
  return result;
}
QString typeFor(int kind) {
  return kind == 1   ? "code"
         : kind == 2 ? "markdown"
         : kind == 3 ? "raw"
                     : QString{};
}
QJsonArray normalizedCells(QJsonArray cells) {
  QSet<QString> ids;
  for (int i = 0; i < cells.size(); ++i) {
    auto cell = cells[i].toObject();
    auto id = cell["id"].toString();
    if (id.isEmpty() || ids.contains(id))
      id = QUuid::createUuid().toString(QUuid::Id128);
    ids.insert(id);
    cell["id"] = id;
    cells[i] = cell;
  }
  return cells;
}
} // namespace
void NotebookCellModel::replace(QVariantList values) {
  bool same = values.size() == cells.size();
  if (same)
    for (int i = 0; i < values.size(); ++i)
      if (values[i].toMap().value("id") != cells[i].toMap().value("id")) {
        same = false;
        break;
      }
  if (!same) {
    beginResetModel();
    cells = std::move(values);
    endResetModel();
    return;
  }
  for (int i = 0; i < values.size(); ++i)
    if (values[i] != cells[i]) {
      cells[i] = values[i];
      emit dataChanged(index(i), index(i), {Qt::UserRole});
    }
}
WorkspaceNotebookDocument::WorkspaceNotebookDocument(EditorDocument *doc)
    : QObject(doc), m_doc(doc),
      m_kernel(new NotebookKernel(QFileInfo(doc->path()).absolutePath(), this)) {
  connect(doc, &EditorDocument::aboutToClose, this, [this] { delete this; });
  m_delay.setSingleShot(true);
  m_delay.setInterval(70);
  m_runtimeDelay.setSingleShot(true);
  m_runtimeDelay.setInterval(80);
  connect(&m_runtimeDelay, &QTimer::timeout, this,
          &WorkspaceNotebookDocument::runtimeChanged);
  connect(doc, &EditorDocument::contentChanged, this, [this] {
    if (!m_mutating) {
      ++m_generation;
      m_state = Loading;
      m_delay.start();
      emit changed();
    }
  });
  connect(doc, &EditorDocument::stateChanged, this,
          &WorkspaceNotebookDocument::changed);
  connect(&m_delay, &QTimer::timeout, this, &WorkspaceNotebookDocument::parse);
  connect(&m_parse, &QFutureWatcher<QVariantMap>::finished, this, [this] {
    m_published = m_running;
    const auto result = m_parse.result();
    if (m_running != m_generation) {
      parse();
      return;
    }
    m_error = result.value("error").toString();
    m_object = QJsonObject::fromVariantMap(result.value("object").toMap());
    m_cells.replace(result.value("cells").toList());
    m_state = m_error.isEmpty() ? Ready : Failed;
    ++m_revision;
    emit changed();
  });
  connect(m_kernel, &NotebookKernel::changed, this, [this] {
    if ((m_kernel->state() == NotebookKernel::Off ||
         m_kernel->state() == NotebookKernel::Failed) &&
        m_runCell >= 0) {
      m_runCell = -1;
      m_error = QStringLiteral("内核已停止，未完成输出保留在本次运行记录中。");
      emit runtimeChanged();
    }
    emit changed();
  });
  connect(
      m_kernel, &NotebookKernel::output, this,
      [this](quint64 run, QJsonObject output, bool clear) {
        if (run != m_run)
          return;
        if (clear) {
          m_runOutputs = {};
          m_runtimeText.clear();
        } else {
          m_runOutputs.append(output);
          auto text = sourceOf(output.value("text"));
          if (text.isEmpty())
            text =
                sourceOf(output.value("data").toObject().value("text/plain"));
          if (output["output_type"] == "error") {
            QStringList lines;
            for (const auto &line : output["traceback"].toArray())
              lines.append(line.toString());
            text = lines.join('\n');
          }
          m_runtimeText += text;
          m_runtimeText = m_runtimeText.left(262144);
          m_runtimeText.remove(QRegularExpression("\x1b\\[[0-?]*[ -/]*[@-~]"));
        }
        if (!m_runtimeDelay.isActive())
          m_runtimeDelay.start();
      });
  connect(
      m_kernel, &NotebookKernel::finished, this,
      [this](quint64 run, int execution) {
        if (run != m_run)
          return;
        const int index = m_runCell;
        m_runCell = -1;
        auto cells = m_object["cells"].toArray();
        // 运行结果只能回填到当时执行的同一源码；外部变更或撤销不能被旧结果覆盖。
        if (m_state != Ready ||
            QCryptographicHash::hash(m_doc->text().toUtf8(),
                                     QCryptographicHash::Sha256) !=
                m_runFingerprint ||
            index < 0 || index >= cells.size() ||
            sourceOf(cells[index].toObject()["source"]) != m_runSource ||
            cells[index].toObject()["id"].toString() != m_runIdentity) {
          m_error = QStringLiteral(
              "源码在运行期间发生变化，输出已保留在运行记录，未覆盖单元格。");
          emit changed();
          return;
        }
        auto cell = cells[index].toObject();
        cell["outputs"] = m_runOutputs;
        cell["execution_count"] = execution;
        cells[index] = cell;
        auto object = m_object;
        object["cells"] = normalizedCells(cells);
        object["nbformat_minor"] = qMax(5, object["nbformat_minor"].toInt());
        // 内核idle事件随后到达，此处只允许本次运行完成后的内部回填。
        const auto before = m_doc->text();
        auto bytes = QJsonDocument(object).toJson(QJsonDocument::Indented);
        bytes.replace("\xe2\x80\xa9", "\\u2029");
        bytes.replace("\xe2\x80\xa8", "\\u2028");
        m_mutating = true;
        const bool ok =
            applyStructuredText(m_doc, before, QString::fromUtf8(bytes));
        m_mutating = false;
        if (ok) {
          ++m_generation;
          parse();
        } else {
          m_error = QStringLiteral(
              "运行输出未能写回编辑缓冲，请复制运行记录后处理文件冲突或容量。");
          emit changed();
        }
        emit runtimeChanged();
      });
  ++m_generation;
  parse();
}
WorkspaceNotebookDocument::~WorkspaceNotebookDocument() {
  // 先停止并删除内核，再销毁单元格和错误状态，避免退出回调读取已析构的成员。
  disconnect(m_kernel, nullptr, this, nullptr);
  disconnect(m_doc, nullptr, this, nullptr);
  auto *kernel=m_kernel;
  m_kernel=nullptr;
  delete kernel;
}
void WorkspaceNotebookDocument::parse() {
  if (m_running != m_published)
    return;
  m_running = m_generation;
  m_state = Loading;
  const auto bytes = m_doc->text().toUtf8();
  emit changed();
  m_parse.setFuture(QtConcurrent::run([bytes] {
    auto value = makeNotebookViewer()->load(bytes, "ipynb");
    if (!value.contains("error"))
      value.insert("object",
                   QJsonDocument::fromJson(bytes).object().toVariantMap());
    return value;
  }));
}
void WorkspaceNotebookDocument::reload() {
  ++m_generation;
  m_state = Loading;
  emit changed();
  parse();
}
QString WorkspaceNotebookDocument::cellSource(int index) const {
  const auto cells = m_object["cells"].toArray();
  return index >= 0 && index < cells.size()
             ? sourceOf(cells[index].toObject()["source"])
             : QString{};
}
int WorkspaceNotebookDocument::cellKind(int index) const {
  const auto cells = m_object["cells"].toArray();
  if (index < 0 || index >= cells.size())
    return 0;
  auto kind = cells[index].toObject()["cell_type"].toString();
  return kind == "code" ? 1 : kind == "markdown" ? 2 : 3;
}
bool WorkspaceNotebookDocument::commit(QJsonObject object) {
  if (!editable())
    return false;
  object["cells"] = normalizedCells(object["cells"].toArray());
  object["nbformat_minor"] = qMax(5, object["nbformat_minor"].toInt());
  auto bytes = QJsonDocument(object).toJson(QJsonDocument::Indented);
  bytes.replace("\xe2\x80\xa9", "\\u2029");
  bytes.replace("\xe2\x80\xa8", "\\u2028");
  if (bytes.size() > 8 * 1024 * 1024) {
    m_error = QStringLiteral("Notebook修改超过8 MiB保存上限。");
    emit changed();
    return false;
  }
  auto check = makeNotebookViewer()->load(bytes, "ipynb");
  if (check.contains("error")) {
    m_error = check.value("error").toString();
    emit changed();
    return false;
  }
  m_mutating = true;
  const bool ok =
      applyStructuredText(m_doc, m_doc->text(), QString::fromUtf8(bytes));
  m_mutating = false;
  if (ok) {
    ++m_generation;
    parse();
  } else {
    m_error = m_doc->error();
    emit changed();
  }
  return ok;
}
bool WorkspaceNotebookDocument::editCell(int index, int kind,
                                         const QString &source, int expected) {
  auto cells = m_object["cells"].toArray();
  if (expected != m_revision || index < 0 || index >= cells.size() ||
      typeFor(kind).isEmpty() || source.size() > 262144)
    return false;
  auto cell = cells[index].toObject();
  cell["source"] = source;
  cell["cell_type"] = typeFor(kind);
  if (kind == 1) {
    if (!cell.contains("outputs"))
      cell["outputs"] = QJsonArray{};
    if (!cell.contains("execution_count"))
      cell["execution_count"] = QJsonValue();
  } else {
    cell.remove("outputs");
    cell.remove("execution_count");
  }
  cells[index] = cell;
  auto object = m_object;
  object["cells"] = cells;
  return commit(object);
}
bool WorkspaceNotebookDocument::appendCell(int kind) {
  if (typeFor(kind).isEmpty())
    return false;
  auto cells = m_object["cells"].toArray();
  if (cells.size() >= 5000)
    return false;
  QJsonObject cell{{"cell_type", typeFor(kind)},
                   {"source", ""},
                   {"metadata", QJsonObject{}},
                   {"id", QUuid::createUuid().toString(QUuid::Id128)}};
  if (kind == 1) {
    cell["outputs"] = QJsonArray{};
    cell["execution_count"] = QJsonValue();
  }
  cells.append(cell);
  auto object = m_object;
  object["cells"] = cells;
  return commit(object);
}
bool WorkspaceNotebookDocument::removeCell(int index) {
  auto cells = m_object["cells"].toArray();
  if (index < 0 || index >= cells.size())
    return false;
  cells.removeAt(index);
  auto object = m_object;
  object["cells"] = cells;
  return commit(object);
}
bool WorkspaceNotebookDocument::moveCell(int index, int direction) {
  auto cells = m_object["cells"].toArray();
  if (index < 0 || index >= cells.size() ||
      (direction != 1 && direction != -1) || index + direction < 0 ||
      index + direction >= cells.size())
    return false;
  auto value = cells[index];
  cells[index] = cells[index + direction];
  cells[index + direction] = value;
  auto object = m_object;
  object["cells"] = cells;
  return commit(object);
}
bool WorkspaceNotebookDocument::clearOutputs(int index) {
  auto cells = m_object["cells"].toArray();
  if (index < 0 || index >= cells.size() || cellKind(index) != 1)
    return false;
  auto cell = cells[index].toObject();
  cell["outputs"] = QJsonArray{};
  cell["execution_count"] = QJsonValue();
  cells[index] = cell;
  auto object = m_object;
  object["cells"] = cells;
  return commit(object);
}
QString WorkspaceNotebookDocument::outputJson() const {
  return QString::fromUtf8(
      QJsonDocument(m_runOutputs).toJson(QJsonDocument::Indented));
}
bool WorkspaceNotebookDocument::runCell(int index) {
  if (!editable() || cellKind(index) != 1 ||
      m_kernel->state() != NotebookKernel::Idle)
    return false;
  const auto cells = m_object["cells"].toArray();
  m_runCell = index;
  m_runSource = cellSource(index);
  m_runIdentity = cells[index].toObject()["id"].toString();
  m_runFingerprint = QCryptographicHash::hash(m_doc->text().toUtf8(),
                                              QCryptographicHash::Sha256);
  m_runOutputs = {};
  m_runtimeText.clear();
  m_error.clear();
  m_run = m_kernel->execute(m_runSource);
  emit runtimeChanged();
  emit changed();
  return m_run != 0;
}
} // namespace exagent
