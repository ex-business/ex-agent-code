#pragma once
#include <QJsonObject>
#include <QLockFile>
#include <memory>
namespace exagent::automation {
QString backgroundFile();
QJsonObject backgroundSettings(QString *error);
bool setBackground(bool enabled, QString *error);
int runSupervisor();
int backgroundCli(const QStringList &args);
// 整个前台生命周期持有意向锁，后台不会在交接间隙抢占项目写入权。
std::unique_ptr<QLockFile> foregroundLease(QString *error);
} // namespace exagent::automation
