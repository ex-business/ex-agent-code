#pragma once
#include <QHash>
#include <QString>
namespace exagent::lsp {
// 只读取编辑器已有上下文，不读取剪贴板、环境变量或执行模板代码。
QHash<QString, QString> snippetContext(const QString &path, const QString &root,
                                     const QString &source, int cursor);
}
