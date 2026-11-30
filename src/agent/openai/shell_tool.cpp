#include "shell_tool.h"
#include <QDir>
#include <QFileInfo>
#include <QProcessEnvironment>
#ifdef Q_OS_UNIX
#include <signal.h>
#endif
namespace exagent::openai {
ShellTool::ShellTool(QObject *parent):QObject(parent){
 connect(&process,&QProcess::started,this,[this]{group=process.processId();});
 timeout.setSingleShot(true);timeout.setInterval(30000);
 connect(&timeout,&QTimer::timeout,this,[this]{forcedFailure=true;output.append("\n终端执行超时。\n");stop();});
 connect(&process,&QProcess::readyReadStandardOutput,this,&ShellTool::drain);
 connect(&process,&QProcess::readyReadStandardError,this,&ShellTool::drain);
 connect(&process,&QProcess::finished,this,[this](int code,QProcess::ExitStatus status){
   drain();stop();if(done)return;done=true;
   emit completed(!forcedFailure && status==QProcess::NormalExit && code==0,QString::fromUtf8(output));
 });
 connect(&process,&QProcess::errorOccurred,this,[this](QProcess::ProcessError error){
   if(error!=QProcess::FailedToStart || done)return;done=true;timeout.stop();
   emit completed(false,QStringLiteral("终端启动失败：")+process.errorString());
 });
}
ShellTool::~ShellTool(){process.disconnect(this);stop();process.waitForFinished(1000);}
void ShellTool::drain(){
 const auto bytes=process.readAllStandardOutput()+process.readAllStandardError();
 const auto remaining=256*1024-output.size();
 if(remaining>0)output.append(bytes.left(remaining));
 if(bytes.size()>remaining){forcedFailure=true;output.append("\n输出超过256KiB，已停止。\n");stop();}
}
void ShellTool::start(const QString &cwd,const QString &command){
 if(done || process.state()!=QProcess::NotRunning)return;
 if(!QFileInfo(cwd).isDir() || command.isEmpty() || command.size()>32768 || command.contains(QChar::Null)){
   done=true;emit completed(false,QStringLiteral("终端工作目录或命令无效。"));return;
 }
 QProcessEnvironment env;env.insert("PATH","/usr/bin:/bin:/usr/sbin:/sbin:/opt/homebrew/bin");env.insert("LANG","en_US.UTF-8");
 process.setProcessEnvironment(env);process.setWorkingDirectory(QDir(cwd).canonicalPath());
#ifdef Q_OS_UNIX
 process.setUnixProcessParameters(QProcess::UnixProcessFlag::CreateNewSession);
#endif
 process.setStandardInputFile(QProcess::nullDevice());
 process.start("/bin/sh",{"-c",command});timeout.start();
}
void ShellTool::stop(){
 timeout.stop();
#ifdef Q_OS_UNIX
 // 只终止本次新建的会话进程组，不能按名称停止用户其他终端。
 if(group>1){::kill(-pid_t(group),SIGKILL);group=0;}
#endif
 if(process.state()!=QProcess::NotRunning)process.kill();
}
}
