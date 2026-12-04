#pragma once
#include <QHash>
#include <QStringList>
#include <QVector>
namespace exagent::lsp {
struct SnippetStop { int index,start,end; QStringList choices; };
struct Snippet { QString text,error; QVector<SnippetStop> stops; };
// 仅展开显式上下文和选项；镜像、嵌套及变换仍拒绝，避免将未解析语法写入源码。
Snippet snippet(const QString &source, const QHash<QString, QString> &variables = {});
}
