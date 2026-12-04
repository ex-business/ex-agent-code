#pragma once
#include <QJsonObject>
#include <QString>
namespace exagent::lsp {
QJsonObject completionDefaults(QJsonObject item, const QJsonObject &defaults);
// 默认使用替换范围；只接受同一行、同一起点且包含请求光标的合法范围。
QJsonObject completionEdit(const QString &source, const QJsonObject &item,
                          int cursor, int wordStart, QString *error);
}
