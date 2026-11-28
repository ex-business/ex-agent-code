#include "review_draft.h"
#include "../task_provider.h"
#include "plugins/diff_review/patch_lines.h"
#include <QDateTime>
#include <QRegularExpression>
#include <QSettings>
namespace exagent {
namespace {
constexpr int Editing = 0, Submitted = 1;
}
TaskReviewDraft::TaskReviewDraft(QObject *parent) : QObject(parent) {
  m_save.setSingleShot(true);
  m_save.setInterval(200);
  connect(&m_save, &QTimer::timeout, this, [this] { save(); });
}
TaskReviewDraft::~TaskReviewDraft() {
  if (m_save.isActive() && !m_key.isEmpty()) {
    m_save.stop();
    QSettings settings;
    settings.setValue(m_key, m_data);
    settings.sync();
  }
}
void TaskReviewDraft::schedule() {
  m_data["submitted"] = Editing;
  m_save.start();
  emit changed();
}

void TaskReviewDraft::bind(const QString &url, const QString &headSha,
                           const QString &baseSha) {
  auto link = tasklinks::parse(url);
  if (link.kind != tasklinks::PullRequest ||
      (!QRegularExpression("^[0-9a-f]{40,64}$").match(headSha).hasMatch() ||
       !QRegularExpression("^[0-9a-f]{40,64}$").match(baseSha).hasMatch()))
    return;
  auto key =
      "task-remote/review-drafts/" +
      review::digest((link.url + '\n' + headSha + '\n' + baseSha).toUtf8());
  if (key == m_key)
    return;
  if (m_save.isActive() || !m_error.isEmpty()) {
    m_save.stop();
    if (!save())
      return;
  }
  m_key = key;
  m_head = headSha;
  m_base = baseSha;
  m_data = QSettings().value(key).toMap();
  m_error.clear();
  emit changed();
}
bool TaskReviewDraft::save() {
  if (m_key.isEmpty())
    return false;
  QSettings s;
  s.setValue(m_key, m_data);
  s.sync();
  m_error = s.status() == QSettings::NoError
                ? QString{}
                : QStringLiteral("审查草稿保存失败，请复制内容保留。");
  emit changed();
  return m_error.isEmpty();
}
void TaskReviewDraft::setBody(const QString &value) {
  if (value.size() > 65536 || value == body())
    return;
  m_data["body"] = value;
  schedule();
}
void TaskReviewDraft::setEvent(int value) {
  if (value < 1 || value > 3 || value == reviewEvent())
    return;
  m_data["event"] = value;
  schedule();
}
bool TaskReviewDraft::addComment(const QString &path, int line, int side,
                                 const QString &body) {
  if (m_key.isEmpty() || path.isEmpty() || path.size() > 4096 || line < 1 ||
      (side != 1 && side != 2) || body.trimmed().isEmpty() ||
      body.size() > 1500 || comments().size() >= 100)
    return false;
  auto items = comments();
  items.append(QVariantMap{{"path", path},
                           {"line", line},
                           {"side", side == 1 ? "LEFT" : "RIGHT"},
                           {"body", body}});
  m_data["comments"] = items;
  m_data["submitted"] = Editing;
  return save();
}
bool TaskReviewDraft::removeComment(int index) {
  auto items = comments();
  if (index < 0 || index >= items.size())
    return false;
  items.removeAt(index);
  m_data["comments"] = items;
  m_data["submitted"] = Editing;
  return save();
}
QVariantList TaskReviewDraft::commentLines(const QString &patch) const {
  auto lines = patch.split('\n');
  auto parsed = review::parsePatch(lines);
  QVariantList rows;
  auto keys = parsed.rows.keys();
  std::sort(keys.begin(), keys.end());
  for (auto key : keys) {
    auto pair = parsed.rows[key];
    if (pair.second)
      rows.append(
          QVariantMap{{"line", pair.second},
                      {"side", 2},
                      {"label", QString::number(pair.second) + " · + · " +
                                    lines.value(key).mid(1).left(100)}});
    else if (pair.first)
      rows.append(
          QVariantMap{{"line", pair.first},
                      {"side", 1},
                      {"label", QString::number(pair.first) + " · − · " +
                                    lines.value(key).mid(1).left(100)}});
    if (rows.size() >= 2000)
      break;
  }
  return rows;
}
void TaskReviewDraft::markSubmitted() {
  m_save.stop();
  m_data["submitted"] = Submitted;
  m_data["lastSubmittedAt"] =
      QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
  save();
}
} // namespace exagent
