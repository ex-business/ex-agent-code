#pragma once
#include <QJsonObject>
#include <QUrl>
namespace exagent::gateway {
// 连接只保存凭据引用；地址不能由模型输出或工作区文件隐式覆盖。
bool validate(const QJsonObject &config, QString *error);
QByteArray credential(const QString &path, QString *error);
QUrl endpoint(const QJsonObject &config);
} // namespace exagent::gateway
