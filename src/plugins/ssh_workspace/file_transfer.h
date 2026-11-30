#pragma once
#include "ssh_service.h"
namespace exagent::ssh {
// 独立传输插件：不复用文本编辑的128KiB协议，不在GUI线程读写大文件。
class FileTransfer final : public QObject {
public:
  FileTransfer(control::Host &, Service &);
  ~FileTransfer() override;

private:
  QJsonObject start(const QJsonObject &, QString *);
  Service &m_ssh;
  QString m_worker;
  QHash<QString, QJsonObject> m_jobs;
  QHash<QString, QProcess *> m_processes;
};
} // namespace exagent::ssh
