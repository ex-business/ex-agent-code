#pragma once
#include <QString>
namespace exagent {
class EditorDocument;
// 专用编辑器写回统一缓冲，不自行写磁盘，继续沿用草稿、冲突及撤销协议。
bool applyStructuredText(EditorDocument *document, const QString &before,
                         const QString &after);
} // namespace exagent
