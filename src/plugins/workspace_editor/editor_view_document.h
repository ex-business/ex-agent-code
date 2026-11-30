#pragma once
#include <QAccessible>
#include <QQuickTextDocument>
#include <QTextDocument>

namespace exagent {
// Qt Quick 的辅助功能接口缓存创建时的文档。替换缓冲前使旧接口失效，
// 下次系统读取时按新文档重建，避免访问已经释放的默认文档或分页缓冲。
inline void attachEditorViewDocument(QQuickTextDocument *view, QTextDocument *document) {
    if (!view || view->textDocument() == document)
        return;
    if (auto *interface = QAccessible::queryAccessibleInterface(view->parent()))
        QAccessible::deleteAccessibleInterface(QAccessible::uniqueId(interface));
    view->setTextDocument(document);
}
}
