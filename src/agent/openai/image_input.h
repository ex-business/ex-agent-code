#pragma once
#include <QJsonArray>
#include <QString>
namespace exagent::openai {
// 仅接收宿主解析的本机附件，不让模型提供任意远程图片地址。
bool imageInput(const QJsonArray &paths,QJsonArray &content,QString &error);
}
