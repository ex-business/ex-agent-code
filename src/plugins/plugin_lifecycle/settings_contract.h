#pragma once
#include <QJsonObject>
namespace exagent::plugins {
// 控件类型、作用域和生效方式使用数字契约；配置只含普通偏好，不接收密钥。
enum SettingKind { TextSetting = 1, IntegerSetting = 2, ChoiceSetting = 3 };
bool validateSettings(const QJsonValue &schema, QString *error);
QJsonObject settingDefaults(const QJsonObject &schema);
bool validateSettingValues(const QJsonObject &schema, const QJsonObject &values,
                           QString *error);
} // namespace exagent::plugins
