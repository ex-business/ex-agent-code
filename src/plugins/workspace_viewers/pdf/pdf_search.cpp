#include "pdf_search.h"
#include "../viewer_data.h"
#include <QtConcurrent>
namespace exagent {
WorkspacePdfSearch::WorkspacePdfSearch(QObject *parent) : QObject(parent) {
  connect(this, &WorkspacePdfSearch::inputChanged, this, [this] {
    cancel();
    m_query.clear();
    m_results.clear();
    m_message.clear();
    emit changed();
  });
  connect(&m_job, &QFutureWatcher<QVariantMap>::finished, this, [this] {
    m_busy = false;
    if (m_generation != m_running) {
      if (!m_query.isEmpty())
        search(m_query, m_case);
      else
        emit changed();
      return;
    }
    const auto result = m_job.result();
    m_results = result.value("results").toList();
    m_message = result.value("error").toString();
    if (result.value("truncated").toBool())
      m_message = QStringLiteral("已达到搜索预算，结果可能不完整。");
    emit changed();
  });
}
WorkspacePdfSearch::~WorkspacePdfSearch() {
  if (m_cancel)
    *m_cancel = true;
}
void WorkspacePdfSearch::cancel() {
  ++m_generation;
  if (m_cancel)
    *m_cancel = true;
  m_query.clear();
  emit changed();
}
void WorkspacePdfSearch::search(const QString &query, bool matchCase) {
  if (m_cancel)
    *m_cancel = true;
  m_query = query;
  m_case = matchCase;
  ++m_generation;
  m_results.clear();
  m_message.clear();
  if (query.isEmpty() || query.size() > 512 || m_token.isEmpty()) {
    if (query.size() > 512)
      m_message = QStringLiteral("搜索文字超过512字符限制。");
    emit changed();
    return;
  }
  if (m_busy) {
    emit changed();
    return;
  }
  // 任务结果发布前不替换future，最新查询等待当前取消完成。
  m_busy = true;
  m_running = m_generation;
  m_cancel = std::make_shared<std::atomic_bool>(false);
  const auto token = m_token;
  const auto cancel = m_cancel;
  emit changed();
  m_job.setFuture(QtConcurrent::run([token, query, matchCase, cancel] {
    return WorkspacePdfProvider::search(token, query, matchCase, cancel);
  }));
  emit changed();
}
} // namespace exagent
