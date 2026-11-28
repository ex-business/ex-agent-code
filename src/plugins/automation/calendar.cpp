#include "calendar.h"
#include "domain/ipc/protocol.h"
#include <QRegularExpression>
#include <QSet>
#include <QTimeZone>
#include <algorithm>
#include <libical/ical.h>
#include <memory>
namespace exagent::automation {
namespace {
using Rule =
    std::unique_ptr<icalrecurrencetype, decltype(&icalrecurrencetype_unref)>;
using Iterator =
    std::unique_ptr<icalrecur_iterator, decltype(&icalrecur_iterator_free)>;
struct Field {
  QList<int> values;
  bool wildcard = false;
};
bool field(QString text, int low, int high, QStringList names, Field *out) {
  text = text.toUpper();
  out->wildcard = text.startsWith('*');
  QSet<int> values;
  const auto number = [&](QString part, bool *ok) {
    int named = names.indexOf(part);
    if (named >= 0) {
      *ok = true;
      return low + named;
    }
    return part.toInt(ok);
  };
  for (auto item : text.split(',')) {
    auto step = item.split('/');
    if (step.size() > 2 || item.isEmpty())
      return false;
    bool ok = true;
    int stride = step.size() == 2 ? step[1].toInt(&ok) : 1;
    if (!ok || stride < 1 || stride > high - low + 1)
      return false;
    int first = low, last = high;
    if (step[0] != "*") {
      auto range = step[0].split('-');
      if (range.size() > 2)
        return false;
      first = number(range[0], &ok);
      if (!ok)
        return false;
      last = range.size() == 2 ? number(range[1], &ok)
                               : (step.size() == 2 ? high : first);
      if (!ok || first < low || last > high || first > last)
        return false;
    }
    for (int n = first; n <= last; n += stride)
      values.insert(n);
  }
  out->values = values.values();
  std::sort(out->values.begin(), out->values.end());
  return !values.isEmpty();
}
bool cron(const QString &expression, QList<Field> *out) {
  auto parts = expression.simplified().split(' ');
  if (parts.size() != 5)
    return false;
  const int lows[]{0, 0, 1, 1, 0}, highs[]{59, 23, 31, 12, 7};
  for (int i = 0; i < 5; i++) {
    Field f;
    QStringList names;
    if (i == 3)
      names = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
               "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
    if (i == 4)
      names = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
    if (!field(parts[i], lows[i], highs[i], names, &f))
      return false;
    out->append(f);
  }
  return true;
}
QDateTime wall(QDate date, QTime time, const QTimeZone &zone) {
  // 夏令时跳过不存在的本地时刻；重复时刻只取第一次，避免同一日历槽执行两次。
  QDateTime value(date, time, zone,
                  QDateTime::TransitionResolution::PreferBefore);
  return value.isValid() && value.date() == date && value.time() == time
             ? value.toUTC()
             : QDateTime{};
}
bool recurrence(const QJsonObject &s, Rule *parsed, int *count,
                QDateTime *until, QString *error) {
  QString expression = s["expression"].toString().toUpper();
  if (expression.startsWith("RRULE:"))
    expression.remove(0, 6);
  QSet<QString> seen;
  QStringList remaining;
  const QSet<QString> keys{"FREQ",     "INTERVAL", "BYSECOND",   "BYMINUTE",
                           "BYHOUR",   "BYDAY",    "BYMONTHDAY", "BYYEARDAY",
                           "BYWEEKNO", "BYMONTH",  "BYSETPOS",   "WKST",
                           "COUNT",    "UNTIL"};
  for (auto item : expression.split(';')) {
    auto parts = item.split('=');
    if (parts.size() != 2 || !keys.contains(parts[0]) ||
        seen.contains(parts[0]) || parts[1].isEmpty()) {
      *error = QStringLiteral("RRULE字段缺失、重复或不受支持。");
      return false;
    }
    seen.insert(parts[0]);
    if (parts[0] == "COUNT") {
      bool ok;
      *count = parts[1].toInt(&ok);
      if (!ok || *count < 1 || *count > 10000) {
        *error = QStringLiteral("RRULE COUNT须为1至10000。");
        return false;
      }
      continue;
    }
    if (parts[0] == "UNTIL") {
      *until = QDateTime::fromString(parts[1], "yyyyMMdd'T'HHmmss'Z'");
      if (!until->isValid() || !parts[1].endsWith('Z')) {
        *error =
            QStringLiteral("RRULE UNTIL须为UTC日期时间，如20270101T000000Z。");
        return false;
      }
      until->setTimeZone(QTimeZone::UTC);
      continue;
    }
    remaining.append(item);
  }
  if (seen.contains("COUNT") && seen.contains("UNTIL")) {
    *error = QStringLiteral("RRULE COUNT与UNTIL不能同时使用。");
    return false;
  }
  parsed->reset(icalrecurrencetype_new_from_string(
      remaining.join(';').toUtf8().constData()));
  if (!*parsed || (*parsed)->freq == ICAL_NO_RECURRENCE ||
      (*parsed)->freq == ICAL_SECONDLY_RECURRENCE || (*parsed)->interval < 1 ||
      (*parsed)->by[ICAL_BY_SECOND].size > 1) {
    *error =
        QStringLiteral("RRULE无效；最小频率为分钟，每分钟只允许一个秒位置。");
    return false;
  }
  for (int i = 0; i < (*parsed)->by[ICAL_BY_SECOND].size; i++)
    if ((*parsed)->by[ICAL_BY_SECOND].data[i] > 59) {
      *error = QStringLiteral("RRULE不支持闰秒。");
      return false;
    }
  return true;
}
} // namespace
bool validate(const QJsonObject &s, QString *error) {
  const QSet<QString> keys{"kind", "expression", "timeZone", "dtstart",
                           "intervalSeconds"};
  for (auto i = s.begin(); i != s.end(); ++i)
    if (!keys.contains(i.key())) {
      *error = QStringLiteral("调度包含未知字段。");
      return false;
    }
  if (!ipc::integer(s["kind"], Interval, Recurrence)) {
    *error = QStringLiteral("调度类型须为数字0、1或2。");
    return false;
  }
  const int kind = s["kind"].toInt();
  if (kind == Interval) {
    if (!ipc::integer(s["intervalSeconds"], 60, 31536000)) {
      *error = QStringLiteral("固定周期须为60至31536000秒。");
      return false;
    }
    return true;
  }
  if (!s["expression"].isString() || s["expression"].toString().size() > 1024 ||
      !QTimeZone(s["timeZone"].toString().toUtf8()).isValid()) {
    *error = QStringLiteral("日历表达式或IANA时区无效。");
    return false;
  }
  if (kind == Cron) {
    QList<Field> fields;
    if (!cron(s["expression"].toString(), &fields)) {
      *error = QStringLiteral(
          "cron须为五字段：分 时 日 月 星期，支持列表、范围和步长。");
      return false;
    }
    return true;
  }
  const auto start =
      QDateTime::fromString(s["dtstart"].toString(), Qt::ISODate);
  if (!start.isValid() || (!s["dtstart"].toString().endsWith('Z') &&
                           !QRegularExpression("[+-][0-9]{2}:[0-9]{2}$")
                                .match(s["dtstart"].toString())
                                .hasMatch())) {
    *error = QStringLiteral("RRULE DTSTART须包含UTC或明确偏移。");
    return false;
  }
  Rule rule(nullptr, &icalrecurrencetype_unref);
  int count = 0;
  QDateTime until;
  return recurrence(s, &rule, &count, &until, error);
}
Occurrence next(const QJsonObject &s, const QDateTime &after) {
  QString error;
  if (!after.isValid() || !validate(s, &error))
    return {{}, error.isEmpty() ? QStringLiteral("计算起点无效。") : error};
  if (s["kind"].toInt() == Interval)
    return {after.toUTC().addSecs(s["intervalSeconds"].toInt()), {}};
  const QTimeZone zone(s["timeZone"].toString().toUtf8());
  const auto local = after.toTimeZone(zone);
  if (s["kind"].toInt() == Cron) {
    QList<Field> f;
    cron(s["expression"].toString(), &f);
    const auto limit = local.date().addYears(100);
    for (QDate day = local.date(); day.isValid() && day <= limit;
         day = day.addDays(1)) {
      if (!f[3].values.contains(day.month()))
        continue;
      const bool dom = f[2].values.contains(day.day()),
                 dow = f[4].values.contains(day.dayOfWeek() % 7) ||
                       (day.dayOfWeek() == 7 && f[4].values.contains(7));
      // Vixie语义：含星号仍须应用步长取值；只有日与星期均受限时才取并集。
      if (!((f[2].wildcard || f[4].wildcard) ? dom && dow : dom || dow))
        continue;
      for (int hour : f[1].values)
        for (int minute : f[0].values) {
          auto at = wall(day, QTime(hour, minute), zone);
          if (at.isValid() && at > after)
            return {at, {}};
        }
    }
    return {{}, QStringLiteral("未来100年没有可用cron时刻。")};
  }
  Rule rule(nullptr, &icalrecurrencetype_unref);
  int count = 0;
  QDateTime until;
  recurrence(s, &rule, &count, &until, &error);
  const auto anchor =
      QDateTime::fromString(s["dtstart"].toString(), Qt::ISODate).toUTC();
  const auto start = anchor.toTimeZone(zone);
  auto initial = icaltime_from_string(
      start.toString("yyyyMMdd'T'HHmmss").toUtf8().constData());
  Iterator iterator(icalrecur_iterator_new(rule.get(), initial),
                    &icalrecur_iterator_free);
  if (!iterator)
    return {{}, QStringLiteral("RRULE组合无法建立迭代器。")};
  if (!count && local > start) {
    auto seek = icaltime_from_string(
        local.toString("yyyyMMdd'T'HHmmss").toUtf8().constData());
    if (!icalrecur_iterator_set_start(iterator.get(), seek))
      return {{}, QStringLiteral("RRULE无法定位下一时刻。")};
  }
  int validCount = 0;
  // COUNT按有效本地时刻计数，跳过DST不存在的时刻，不消耗次数。
  for (int i = 0; i < 20000; i++) {
    auto t = icalrecur_iterator_next(iterator.get());
    if (icaltime_is_null_time(t))
      return {{}, {}, true};
    auto at = wall(QDate(t.year, t.month, t.day),
                   QTime(t.hour, t.minute, t.second), zone);
    if (!at.isValid())
      continue;
    if (at < anchor)
      continue;
    if (until.isValid() && at > until)
      return {{}, {}, true};
    ++validCount;
    if (count && validCount > count)
      return {{}, {}, true};
    if (at > after)
      return {at, {}};
  }
  return {{},
          QStringLiteral("RRULE计算超过20000次预算，已停止调度而非重放任务。")};
}
} // namespace exagent::automation
