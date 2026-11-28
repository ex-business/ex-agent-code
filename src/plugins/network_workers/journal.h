#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QLockFile>
#include <memory>
namespace exagent::mesh {
// 配置与逐任务日志分开，网络轮询不会反复序列化整份聊天或全部结果。
class Journal {
public:
  Journal();
  bool ready() const { return bool(m_lock); }
  QString error() const { return m_error; }
  QJsonObject configuration() const;
  QString rootPath() const { return m_root; }
  static QJsonObject loadSnapshot(const QString &root);
  QJsonObject get(const QString &kind, const QString &id) const;
  bool put(const QString &kind, const QJsonObject &);
  bool configure(const QJsonObject &);
  bool archive(const QString &kind, const QString &id);

private:
  static QJsonObject read(const QString &);
  bool write(const QString &, const QJsonObject &, int limit);
  QString m_root, m_error;
  std::unique_ptr<QLockFile> m_lock;
};
} // namespace exagent::mesh
