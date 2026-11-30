#pragma once
#include <QObject>
#include <QProcess>
#include <QTimer>
namespace exagent::openai {
// 单次审批对应一个异步Shell；不读取登录配置，不继承宿主凭据环境。
class ShellTool final : public QObject {
 Q_OBJECT
public:
 explicit ShellTool(QObject *parent=nullptr);
 ~ShellTool() override;
 void start(const QString &cwd,const QString &command);
 void stop();
signals:
 void completed(bool success,QString output);
private:
 void drain();
 QProcess process;
 QTimer timeout;
 QByteArray output;
 qint64 group=0;
 bool forcedFailure=false;
 bool done=false;
};
}
