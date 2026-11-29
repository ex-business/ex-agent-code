#pragma once
#include "application/chat/chat_controller.h"
#include <QFutureWatcher>
namespace exagent::sharing {
// 上传归属于已认证设备和会话；文件发布与模型执行分开。
class AttachmentUpload final : public QObject {
public:
  enum State { Receiving = 0, Preparing = 1, Published = 2 };
  explicit AttachmentUpload(ChatController &chat);
  QJsonObject execute(const QString &session, const QString &device,
                      const QString &action, const QJsonObject &,
                      QString *error);

private:
  ChatController &m_chat;
  QString m_root;
  QSet<QString> m_pending;
  QHash<QString, QVariantMap> m_results;
};
} // namespace exagent::sharing
