#pragma once
#include <QJsonObject>
namespace exagent::bots {
// 记忆仅由显式编辑写入；模型输出不会自动成为可信职责或权限。
class MemoryStore {
public:
  QJsonObject read(const QString &bot, QString *error) const;
  QJsonObject save(const QString &bot, int revision, const QString &text,
                   QString *error) const;
};
} // namespace exagent::bots
