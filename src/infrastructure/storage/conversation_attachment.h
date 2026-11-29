#pragma once
#include "conversation_image.h"
namespace exagent {
// 普通附件保留原始字节；图片继续沿用既有导入路径。
ImageImport storeConversationFile(const QByteArray &bytes,
                                  const QString &directory,
                                  const QString &name);
ImageImport importConversationAttachment(const QString &source,
                                         const QString &directory,
                                         const QVariantMap &attachment);
} // namespace exagent
