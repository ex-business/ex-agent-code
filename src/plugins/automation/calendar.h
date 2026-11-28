#pragma once
#include <QDateTime>
#include <QJsonObject>
namespace exagent::automation {
enum ScheduleKind { Interval = 0, Cron = 1, Recurrence = 2 };
struct Occurrence {
  QDateTime at;
  QString error;
  bool exhausted = false;
};
// 计算只处理日历，不读取聊天、账号或文件；可安全在后台线程调用。
bool validate(const QJsonObject &, QString *error);
Occurrence next(const QJsonObject &, const QDateTime &after);
} // namespace exagent::automation
