#pragma once
#include <QJsonObject>
namespace exagent::acp {
// 连接由用户选择的本机可执行文件构成，不从模型响应中接收命令或环境覆盖。
bool validate(const QJsonObject &connection, QString *error, bool inspectExecutable = true);
QString identity(const QJsonObject &connection);
}
