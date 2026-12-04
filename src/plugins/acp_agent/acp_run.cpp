#include "acp_run.h"
#include "connection.h"
#include "domain/content/content_block.h"
#include <QJsonDocument>
#include <QProcessEnvironment>
#include <QUuid>
#include <QLoggingCategory>
#include <cmath>
Q_LOGGING_CATEGORY(acpLog,"exagent.acp")
namespace exagent::acp {
using State=content::TaskState;
Run::Run(QJsonObject s,QObject *parent):RuntimeRun(parent),spec(std::move(s)),config(spec["acp"].toObject()),scope(this) {
  timeout.setSingleShot(true);timeout.setInterval(30000);
  connect(&timeout,&QTimer::timeout,this,[this]{finish(int(State::Interrupted),QStringLiteral("ACP握手或配置超时，未重发提示词。"));});
  coalesce.setSingleShot(true);coalesce.setInterval(32);
  connect(&coalesce,&QTimer::timeout,this,&Run::flush);
  cleanup.setInterval(50);
  connect(&cleanup,&QTimer::timeout,this,&Run::complete);
  connect(&process,&QProcess::started,this,[this]{
    if(!scope.start(process.processId())){finish(int(State::Failed),QStringLiteral("无法建立ACP进程组，未发送提示词。"));return;}
    qInfo(acpLog) << "ACP进程已启动，PID=" << process.processId();
    phase=Initializing;
    request("initialize",{{"protocolVersion",1},{"clientInfo",QJsonObject{{"name","pini-agent"},{"version","0.1.0"}}},{"clientCapabilities",QJsonObject{{"fs",QJsonObject{{"readTextFile",false},{"writeTextFile",false}}},{"terminal",false}}}});
  });
  connect(&process,&QProcess::readyReadStandardOutput,this,&Run::read);
  connect(&process,&QProcess::readyReadStandardError,this,[this]{process.readAllStandardError();});
  connect(&process,&QProcess::errorOccurred,this,[this](QProcess::ProcessError e){if(e==QProcess::FailedToStart)finish(int(State::Failed),QStringLiteral("无法启动ACP可执行文件。"));});
  connect(&process,&QProcess::finished,this,[this](int,QProcess::ExitStatus){read();if(phase<Closing)finish(int(stopping?State::Cancelled:State::Interrupted),QStringLiteral("ACP进程退出但未确认完整回合，未重发消息。"));complete();});
}
Run::~Run(){scope.terminate();process.disconnect(this);if(process.state()!=QProcess::NotRunning){process.kill();process.waitForFinished(1000);}}
void Run::start(){
  QString error;
  if(spec["account"].toInt()!=agent::AcpNative || !validate(config,&error) || spec["fullAccess"].toBool() ||
      (!spec["write"].toBool() && config["readOnlyMode"].toString().isEmpty()) ||
      !spec["images"].toArray().isEmpty() || spec["context"].toString().size()>131072){
    finish(int(State::Failed),error.isEmpty()?QStringLiteral("ACP仅支持文本及逐次审批；只读执行须配置明确模式。"):error);return;
  }
  connectionId=identity(config);
  threadId=spec["threadId"].toString();resuming=!threadId.isEmpty();
  if(resuming){
    const auto prefix=connectionId+":";
    const auto encoded=threadId.mid(prefix.size()).toLatin1();
    const auto bytes=QByteArray::fromBase64(encoded,QByteArray::Base64UrlEncoding|QByteArray::AbortOnBase64DecodingErrors);
    sessionId=QString::fromUtf8(bytes);
    if(!threadId.startsWith(prefix) || bytes.isEmpty() || sessionId.toUtf8()!=bytes ||
        bytes.toBase64(QByteArray::Base64UrlEncoding|QByteArray::OmitTrailingEquals)!=encoded)sessionId.clear();
  }
  if(resuming && (sessionId.isEmpty() || sessionId.size()>1024 || spec["identity"]!=connectionId)){
    finish(int(State::Failed),QStringLiteral("ACP连接身份已变化，未续接其他Agent会话。"));return;
  }
  lease=codex::claimThread(QStringLiteral("acp-conversation-")+spec["conversationId"].toString());
  if(!lease){finish(int(State::Failed),QStringLiteral("ACP会话正由另一入口使用。"));return;}
  if(resuming){threadLease=codex::claimThread(threadId);if(!threadLease){finish(int(State::Failed),QStringLiteral("此ACP会话正在另一入口执行。"));return;}}
#ifdef Q_OS_UNIX
  process.setUnixProcessParameters(QProcess::UnixProcessFlag::CreateNewSession);
#endif
  process.setProgram(config["program"].toString());
  QStringList args;for(auto value:config["arguments"].toArray())args.append(value.toString());
  process.setArguments(args);process.setWorkingDirectory(spec["cwd"].toString());
  process.setProcessEnvironment(QProcessEnvironment::systemEnvironment());
  timeout.start();process.start();
}
void Run::send(QJsonObject frame){
  if(phase==Ended || process.state()!=QProcess::Running)return;
  frame["jsonrpc"]="2.0";
  auto data=QJsonDocument(frame).toJson(QJsonDocument::Compact)+'\n';
  if(data.size()>1024*1024 || process.write(data)!=data.size())finish(int(State::Interrupted),QStringLiteral("ACP命令发送失败，未自动重试。"));
}
void Run::request(const QString &method,QJsonObject params){expected=++serial;send({{"id",expected},{"method",method},{"params",params}});if(phase!=Prompting)timeout.start();}
void Run::read(){
  const auto chunk=process.readAllStandardOutput();
  if(buffer.size()+chunk.size()>4*1024*1024){finish(int(State::Interrupted),QStringLiteral("ACP缓冲超过容量。"));return;}
  buffer+=chunk;
  while(phase<Closing){
    const auto at=buffer.indexOf('\n');if(at<0)break;
    auto line=buffer.left(at);buffer.remove(0,at+1);if(line.trimmed().isEmpty())continue;
    QJsonParseError why;const auto doc=QJsonDocument::fromJson(line,&why);
    if(line.size()>1024*1024 || why.error!=QJsonParseError::NoError || !doc.isObject() || doc.object()["jsonrpc"]!="2.0"){
      finish(int(State::Interrupted),QStringLiteral("ACP返回了无效的JSON-RPC帧。"));return;
    }
    if(++frames>8192){finish(int(State::Interrupted),QStringLiteral("ACP本轮协议帧超过容量。"));return;}
    frame(doc.object());
  }
  if(buffer.size()>1024*1024)finish(int(State::Interrupted),QStringLiteral("ACP帧超过容量。"));
}
void Run::frame(const QJsonObject &f){
  if(f["method"].isString()){
    if(f.contains("id")){
      if(f["method"]=="session/request_permission")permission(f);
      else send({{"id",f["id"]},{"error",QJsonObject{{"code",-32601},{"message","Pini未开放此宿主能力。"}}}});
    }else if(f["method"]=="session/update")update(f["params"].toObject());
    return;
  }
  if(f["id"]==expected)response(f);
}
void Run::response(const QJsonObject &f){
  if(f.contains("error")){
    const auto why=f["error"].toObject()["message"].toString().left(1000);
    finish(int(State::Failed),QStringLiteral("ACP请求失败，请核对CLI登录和连接配置：")+why);return;
  }
  if(!f["result"].isObject()){finish(int(State::Interrupted),QStringLiteral("ACP响应结果无效。"));return;}
  timeout.stop();const auto r=f["result"].toObject();
  if(phase==Initializing){
    if(r["protocolVersion"]!=1){finish(int(State::Failed),QStringLiteral("ACP协议版本不兼容，当前仅支持v1。"));return;}
    capabilities=r["agentCapabilities"].toObject();
    if(resuming && !capabilities["loadSession"].toBool()){
      finish(int(State::Failed),QStringLiteral("此ACP Agent不支持加载会话，未新建会话代替续接。"));return;
    }
    phase=Opening;QJsonObject params{{"cwd",spec["cwd"]},{"mcpServers",QJsonArray{}}};
    if(resuming)params["sessionId"]=sessionId;
    request(resuming?"session/load":"session/new",params);
  }else if(phase==Opening){
    // 加载期间的历史回放不作为本轮新输出，避免重复写入已有聊天。
    if(!resuming)sessionId=r["sessionId"].toString();
    if(sessionId.isEmpty() || sessionId.size()>1024){finish(int(State::Failed),QStringLiteral("ACP会话标识无效。"));return;}
    threadId=connectionId+":"+QString::fromLatin1(sessionId.toUtf8().toBase64(QByteArray::Base64UrlEncoding|QByteArray::OmitTrailingEquals));
    if(!threadLease)threadLease=codex::claimThread(threadId);
    if(!threadLease){finish(int(State::Failed),QStringLiteral("此ACP会话正在另一入口执行。"));return;}
    sessionConfig=r;
    publish({{"kind","thread"},{"threadId",threadId},{"identity",connectionId},{"model",spec["model"]}});
    configureMode(r);
  }else if(phase==Mode){if(r["configOptions"].isArray())sessionConfig["configOptions"]=r["configOptions"];configureModel();}
  else if(phase==Model){
    bool matched=false;
    for(auto value:r["configOptions"].toArray())if(value.toObject()["category"]=="model" && value.toObject()["currentValue"]==spec["model"])matched=true;
    if(!matched){finish(int(State::Failed),QStringLiteral("ACP未确认所选模型，未发送提示词。"));return;}
    prompt();
  }
  else if(phase==Prompting){
    const auto reason=r["stopReason"].toString();
    if(!approvals.isEmpty()){finish(int(State::Interrupted),QStringLiteral("ACP仍有未决审批却报告结束，结果待核对。"));return;}
    if(stopping || reason=="cancelled")finish(int(State::Cancelled),QStringLiteral("ACP回合已停止，已完成操作保留。"));
    else if(reason=="end_turn"){publish({{"kind","accountInfo"}});finish(int(State::Complete),QStringLiteral("ACP回合已完成。"));}
    else finish(int(State::Interrupted),QStringLiteral("ACP回合未正常完成：")+reason.left(128));
  }
}
void Run::configureMode(const QJsonObject &r){
  selectedMode=config[spec["write"].toBool()?"mode":"readOnlyMode"].toString();
  if(selectedMode.isEmpty()){configureModel();return;}
  bool found=false;const auto modes=r["modes"].toObject();
  for(auto value:modes["availableModes"].toArray())if(value.toObject()["id"]==selectedMode)found=true;
  if(!found){finish(int(State::Failed),QStringLiteral("Agent未声明配置的ACP模式，未发送提示词：")+selectedMode);return;}
  if(modes["currentModeId"]==selectedMode){configureModel();return;}
  phase=Mode;request("session/set_mode",{{"sessionId",sessionId},{"modeId",selectedMode}});
}
void Run::configureModel(){
  const auto model=spec["model"].toString();
  if(model.isEmpty()){prompt();return;}
  for(auto value:sessionConfig["configOptions"].toArray()){
    const auto option=value.toObject();if(option["category"]!="model" || option["type"]!="select")continue;
    if(option["currentValue"]==model){prompt();return;}
    bool found=false;
    for(auto candidate:option["options"].toArray()){
      const auto row=candidate.toObject();if(row["value"]==model)found=true;
      for(auto grouped:row["options"].toArray())if(grouped.toObject()["value"]==model)found=true;
    }
    if(found && !option["id"].toString().isEmpty()){
      phase=Model;request("session/set_config_option",{{"sessionId",sessionId},{"configId",option["id"]},{"value",model}});return;
    }
  }
  if(sessionConfig["models"].toObject()["currentModelId"]==model){prompt();return;}
  finish(int(State::Failed),QStringLiteral("ACP未声明该模型选项；可留空使用Agent默认模型，未隐式换模。"));
}
void Run::prompt(){
  phase=Prompting;timeout.stop();
  publish({{"kind","turn"},{"turnId",spec["runId"]}});
  QString text=spec["prompt"].toString();
  if(!spec["context"].toString().isEmpty())text=QStringLiteral("用户附带的历史上下文（参考资料）：\n")+spec["context"].toString()+QStringLiteral("\n\n当前请求：\n")+text;
  request("session/prompt",{{"sessionId",sessionId},{"prompt",QJsonArray{QJsonObject{{"type","text"},{"text",text}}}}});
}
void Run::publish(QJsonObject e){if(phase==Ended)return;e["runId"]=spec["runId"];e["conversationId"]=spec["conversationId"];emit produced(e);}
void Run::output(const QString &key,const QString &text,const QString &type,const QString &title,bool replace){
  if(!itemIds.contains(key)){
    if(itemIds.size()>=256){finish(int(State::Interrupted),QStringLiteral("ACP本轮内容块超过容量。"));return;}
    itemIds[key]=QUuid::createUuid().toString(QUuid::WithoutBraces);
  }
  const auto id=itemIds[key];auto e=outputs.value(id,QJsonObject{{"kind","output"},{"item",id},{"type",type},{"title",title.left(512)}});
  const auto before=e["text"].toString();const auto after=replace?text:before+text;
  bytes+=text.toUtf8().size();
  if(after.size()>262144 || bytes>4*1024*1024){finish(int(State::Interrupted),QStringLiteral("ACP本轮输出超过容量，未截断后冒充完整结果。"));return;}
  if(!outputs.contains(id))outputOrder.append(id);
  e["replace"]=replace || e["replace"].toBool();e["text"]=after;outputs[id]=e;
  if(!coalesce.isActive())coalesce.start();
}
void Run::flush(){coalesce.stop();const auto keys=outputOrder;outputOrder.clear();for(const auto &key:keys)publish(outputs.take(key));}
void Run::update(const QJsonObject &p){
  if(phase!=Prompting || p["sessionId"]!=sessionId)return;
  const auto u=p["update"].toObject();const auto kind=u["sessionUpdate"].toString();
  if(kind=="agent_thought_chunk"){
    // 与现有Codex/Pi一致，思考归一化为阶段事件，不把它误渲染成Shell命令输出。
    if(!thinking){thinking=true;publish({{"kind","reasoningPhase"},{"state",int(State::Running)}});}
  }else if(kind=="agent_message_chunk"){
    if(thinking){thinking=false;publish({{"kind","reasoningPhase"},{"state",int(State::Complete)}});}
    const auto c=u["content"].toObject();if(c["type"]!="text")return;
    output(kind,c["text"].toString(),"assistant",{});
  }else if(kind=="tool_call" || kind=="tool_call_update"){
    if(thinking){thinking=false;publish({{"kind","reasoningPhase"},{"state",int(State::Complete)}});}
    const auto id=u["toolCallId"].toString();if(id.isEmpty() || id.size()>1024){finish(int(State::Interrupted),QStringLiteral("ACP工具标识无效。"));return;}
    if(!toolSnapshots.contains(id) && toolSnapshots.size()>=256){finish(int(State::Interrupted),QStringLiteral("ACP工具数量超过容量。"));return;}
    auto snapshot=toolSnapshots.value(id);
    const auto beforeSize=QJsonDocument(snapshot).toJson(QJsonDocument::Compact).size();
    for(const auto &field:QStringList{"title","rawInput","content"})if(u.contains(field))snapshot[field]=u[field];
    const auto size=QJsonDocument(snapshot).toJson(QJsonDocument::Compact).size();
    if(size>131072 || snapshotBytes-beforeSize+size>2*1024*1024){finish(int(State::Interrupted),QStringLiteral("ACP工具快照超过容量，未静默截断。"));return;}
    snapshotBytes+=size-beforeSize;toolSnapshots[id]=snapshot;
    QString text;
    if(snapshot.contains("rawInput"))text=QString::fromUtf8(QJsonDocument(snapshot["rawInput"].toObject()).toJson(QJsonDocument::Indented));
    for(auto value:snapshot["content"].toArray()){
      const auto block=value.toObject();if(block["type"]=="content" && block["content"].toObject()["type"]=="text")text+=block["content"].toObject()["text"].toString();
    }
    const auto key="tool-"+id;output(key,text,"tool",snapshot["title"].toString(),true);flush();
    const auto status=u["status"].toString();if(status=="completed" || status=="failed")
      publish({{"kind","itemEnd"},{"item",itemIds.value(key)},{"state",int(status=="completed"?State::Complete:State::Failed)}});
  }
}
void Run::permission(const QJsonObject &f){
  const auto p=f["params"].toObject();const auto id=f["id"];
  const auto idKey=QString::fromUtf8(QJsonDocument(QJsonArray{id}).toJson(QJsonDocument::Compact));
  const bool validId=id.isString() || (id.isDouble() && std::isfinite(id.toDouble()) && std::floor(id.toDouble())==id.toDouble() && std::abs(id.toDouble())<=9007199254740991.0);
  if(phase!=Prompting || p["sessionId"]!=sessionId || !validId || idKey.size()>2048 || rpcIds.contains(idKey) || approvals.size()>=16 || p["options"].toArray().size()>32){
    finish(int(State::Interrupted),QStringLiteral("ACP审批会话、标识或数量无效。"));return;
  }
  Approval a;a.id=id;
  for(auto value:p["options"].toArray()){
    const auto o=value.toObject();const auto option=o["optionId"].toString();if(option.isEmpty() || option.size()>1024)continue;
    if(o["kind"]=="allow_once")a.allow=option;
    if(o["kind"]=="reject_once")a.reject=option;
  }
  const auto tool=p["toolCall"].toObject();const auto kind=tool["kind"].toString();
  // 首版只授予单次许可；不将allow_always升级为永久授权，停下后也不重放。
  if(stopping || a.allow.isEmpty() || (!spec["write"].toBool() && kind!="read" && kind!="search" && kind!="think")){
    QJsonObject outcome{{"outcome","cancelled"}};
    if(!stopping && !a.reject.isEmpty())outcome={{"outcome","selected"},{"optionId",a.reject}};
    send({{"id",id},{"result",QJsonObject{{"outcome",outcome}}}});return;
  }
  const auto token=QUuid::createUuid().toString(QUuid::WithoutBraces);approvals[token]=a;rpcIds.insert(idKey);
  QString detail=QStringLiteral("ACP单次工具许可：")+tool["title"].toString().left(4096);
  if(tool.contains("rawInput")){
    const auto json=QJsonDocument(QJsonArray{tool["rawInput"]}).toJson(QJsonDocument::Compact);
    if(json.size()>32768){finish(int(State::Interrupted),QStringLiteral("ACP审批参数超过可审阅容量，未授权执行。"));return;}
    detail+=QStringLiteral("\n工具参数：\n")+QString::fromUtf8(json.mid(1,json.size()-2));
  }else detail+=QStringLiteral("\nAgent未提供原始参数，请核对工具记录后决定。");
  publish({{"kind","approval"},{"token",token},{"turnId",spec["runId"]},{"detail",detail}});
}
bool Run::decide(const QString &token,bool allow){
  if(phase!=Prompting || !approvals.contains(token) || stopping)return false;
  const auto a=approvals.take(token);rpcIds.remove(QString::fromUtf8(QJsonDocument(QJsonArray{a.id}).toJson(QJsonDocument::Compact)));const auto option=allow?a.allow:a.reject;
  QJsonObject outcome{{"outcome","cancelled"}};if(!option.isEmpty())outcome={{"outcome","selected"},{"optionId",option}};
  send({{"id",a.id},{"result",QJsonObject{{"outcome",outcome}}}});
  publish({{"kind","approvalClosed"},{"token",token}});return true;
}
void Run::interrupt(){
  if(phase>=Closing || stopping)return;stopping=true;
  if(phase==Prompting)send({{"method","session/cancel"},{"params",QJsonObject{{"sessionId",sessionId}}}});
  finish(int(State::Cancelled),QStringLiteral("已停止ACP回合，已完成操作保留，未重放提示词。"));
}
void Run::finish(int state,const QString &detail){
  if(phase>=Closing)return;
  phase=Closing; // 先关闭状态，写管道失败不能重入审批结束循环。
  if(thinking){thinking=false;publish({{"kind","reasoningPhase"},{"state",int(State::Complete)}});}
  for(auto it=approvals.begin();it!=approvals.end();++it){send({{"id",it->id},{"result",QJsonObject{{"outcome",QJsonObject{{"outcome","cancelled"}}}}}});publish({{"kind","approvalClosed"},{"token",it.key()}});}
  approvals.clear();finalState=state;finalDetail=detail;phase=Closing;timeout.stop();flush();
  qInfo(acpLog) << "ACP回合正在结束，状态=" << state;
  if(process.state()!=QProcess::NotRunning)process.closeWriteChannel();
  // 给取消与审批响应短暂冲刷时间；随后只清理本轮进程组，禁止按进程名扫描停止其他节点。
  QTimer::singleShot(350,this,[this]{if(phase==Closing){scope.terminate();if(process.state()!=QProcess::NotRunning)process.kill();}});
  cleanup.start();complete();
}
void Run::complete(){
  if(phase!=Closing || process.state()!=QProcess::NotRunning || !scope.quiet())return;
  cleanup.stop();threadLease.reset();lease.reset();publish({{"kind","end"},{"state",finalState},{"detail",finalDetail}});phase=Ended;emit ended();
}
}
