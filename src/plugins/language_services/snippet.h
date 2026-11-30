#pragma once
#include <QString>
#include <QVector>
namespace exagent::lsp {
struct SnippetStop { int index,start,end; };
struct Snippet { QString text,error; QVector<SnippetStop> stops; };
// 只展开有明确语义的占位符；未知变量/变换拒绝，不能将模板语法写入源码。
Snippet snippet(const QString &source);
}
