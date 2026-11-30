#include "settings_contract.h"
#include "domain/ipc/protocol.h"
#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>
namespace exagent::plugins {
namespace {
bool keys(const QJsonObject &o, const QSet<QString> &allowed) {
  for (auto it = o.begin(); it != o.end(); ++it)
    if (!allowed.contains(it.key()))
      return false;
  return true;
}
bool label(const QJsonValue &v, bool optional = false) {
  if (optional && v.isUndefined())
    return true;
  if (v.isString())
    return !v.toString().trimmed().isEmpty() && v.toString().size() <= 1024;
  if (!v.isObject())
    return false;
  const auto o = v.toObject();
  if (o.isEmpty() || o.size() > 16 || !o.contains("default"))
    return false;
  const QRegularExpression language(
      "^(default|[a-z]{2,3}(-[A-Za-z0-9]{2,8})*)$");
  for (auto it = o.begin(); it != o.end(); ++it)
    if (!language.match(it.key()).hasMatch() || !it.value().isString() ||
        it.value().toString().trimmed().isEmpty() ||
        it.value().toString().size() > 1024)
      return false;
  return true;
}
bool valueValid(const QJsonObject &field, const QJsonValue &value) {
  switch (field["kind"].toInt()) {
  case TextSetting:
    return value.isString() &&
           value.toString().size() <= field["maxLength"].toInt();
  case IntegerSetting:
    return ipc::integer(value, field["minimum"].toInt(),
                        field["maximum"].toInt());
  case ChoiceSetting:
    for (const auto &entry : field["options"].toArray())
      if (entry.toObject()["value"] == value)
        return true;
  }
  return false;
}
} // namespace
bool validateSettings(const QJsonValue &input, QString *error) {
  if (input.isUndefined())
    return true; // 旧插件无设置贡献时保持原有行为。
  auto fail = [&] {
    *error = QStringLiteral("插件设置声明无效或超过支持范围。");
    return false;
  };
  if (!input.isObject())
    return fail();
  const auto schema = input.toObject();
  if (!keys(schema, {"version", "scope", "effect", "title", "fields"}) ||
      schema["version"] != 1 || schema["scope"] != 1 || schema["effect"] != 1 ||
      !label(schema["title"]) || !schema["fields"].isArray() ||
      schema["fields"].toArray().isEmpty() ||
      schema["fields"].toArray().size() > 32)
    return fail();
  QSet<QString> seen;
  const QRegularExpression id("^[a-z][a-z0-9-]{0,63}$");
  for (const auto &v : schema["fields"].toArray()) {
    const auto f = v.toObject();
    const auto key = f["id"].toString();
    if (!v.isObject() || !id.match(key).hasMatch() || key == "constructor" ||
        key == "prototype" || seen.contains(key) || !label(f["title"]) ||
        !label(f["description"], true) ||
        !ipc::integer(f["kind"], TextSetting, ChoiceSetting))
      return fail();
    seen.insert(key);
    QSet<QString> allowed{"id", "kind", "title", "description", "default"};
    const auto kind = f["kind"].toInt();
    if (kind == TextSetting) {
      allowed.insert("maxLength");
      if (!ipc::integer(f["maxLength"], 1, 4096))
        return fail();
    } else if (kind == IntegerSetting) {
      allowed.insert("minimum");
      allowed.insert("maximum");
      if (!ipc::integer(f["minimum"], -1000000, 1000000) ||
          !ipc::integer(f["maximum"], -1000000, 1000000) ||
          f["minimum"].toInt() > f["maximum"].toInt())
        return fail();
    } else {
      allowed.insert("options");
      const auto options = f["options"].toArray();
      if (!f["options"].isArray() || options.isEmpty() || options.size() > 32)
        return fail();
      QSet<int> values;
      for (const auto &entry : options) {
        const auto option = entry.toObject();
        if (!entry.isObject() || !keys(option, {"value", "title"}) ||
            !ipc::integer(option["value"], -1000000, 1000000) ||
            !label(option["title"]) || values.contains(option["value"].toInt()))
          return fail();
        values.insert(option["value"].toInt());
      }
    }
    if (!keys(f, allowed) || !valueValid(f, f["default"]))
      return fail();
  }
  return true;
}
QJsonObject settingDefaults(const QJsonObject &schema) {
  QJsonObject result;
  for (const auto &v : schema["fields"].toArray()) {
    const auto f = v.toObject();
    result.insert(f["id"].toString(), f["default"]);
  }
  return result;
}
bool validateSettingValues(const QJsonObject &schema, const QJsonObject &values,
                           QString *error) {
  if (values.size() != schema["fields"].toArray().size()) {
    *error = QStringLiteral("插件设置字段不完整或包含未知字段。");
    return false;
  }
  for (const auto &v : schema["fields"].toArray()) {
    const auto f = v.toObject();
    const auto id = f["id"].toString();
    if (!valueValid(f, values[id])) {
      *error = QStringLiteral("插件设置值无效：") + id;
      return false;
    }
  }
  return true;
}
} // namespace exagent::plugins
