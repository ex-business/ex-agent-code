#pragma once
#include "plugins/workbench_control/control_host.h"
namespace exagent::plugins {
enum class PluginRuntimeState : int { NotLoaded=0, Available=1, Running=2, Disabled=3, Failed=4, Busy=5 };
// 只读取随发行包固定的内置贡献，不将第三方清单当作宿主生命周期授权。
QJsonObject builtinCatalog(control::Host &, QString *error);
QJsonObject enableBuiltin(control::Host &, const QJsonObject &, QString *error);
}
