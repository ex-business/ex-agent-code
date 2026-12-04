#include "plugins/account_profiles/account_profiles.h"
#include "plugins/workbench_control/control_host.h"
#include "infrastructure/ipc/rpc_channel.h"
namespace exagent::builtin {
void install_acp_agent(control::Host &host){
  host.add("acp.create",{"name","model","connection"},[&host](const QJsonObject &p,QString *error){
    if(!p["name"].isString() || (p.contains("model") && !p["model"].isString()) || !p["connection"].isObject()){*error=QStringLiteral("ACP连接参数类型无效。");return QJsonObject{};}
    auto *profiles=qobject_cast<accounts::Profiles *>(host.chat.agent()->accountProfiles());
    const auto id=profiles->createAcp(p["name"].toString(),p["model"].toString(),p["connection"].toObject().toVariantMap());
    if(id.isEmpty())*error=profiles->error();return QJsonObject{{"id",id}};
  });
  host.add("acp.configure",{"model","write"},[&host](const QJsonObject &p,QString *error){
    auto *agent=host.chat.agent();
    if(!p["model"].isString() || p["model"].toString().size()>128 || !ipc::integer(p["write"],0,1) || agent->account()!=7 || agent->busy() || !host.chat.projects()->writable()){
      *error=QStringLiteral("请先选择可写的ACP会话并等待当前回合结束。");return QJsonObject{};
    }
    agent->configure(7,p["model"].toString(),p["write"].toInt()==1,false);
    if(agent->account()!=7 || agent->model()!=p["model"].toString().trimmed() || agent->workspaceWrite()!=(p["write"].toInt()==1) || agent->fullAccess())*error=QStringLiteral("ACP会话设置未保存。");
    return QJsonObject{{"configured",error->isEmpty()?1:0}};
  });
}
}
