#include "team_runtime.h"
#include "runtime_helpers.h"
#include "orchestration/node_outputs.h"
#include "orchestration/requirement_flow.h"
#include <QCryptographicHash>
#include <QFileInfo>
#include <QUrl>
#include <algorithm>
namespace exagent::teams {
namespace {
using Index=QHash<QString,QJsonObject>;
Index index(const QJsonObject &root,const QString &key){Index out;for(const auto &v:root[key].toArray()){const auto o=v.toObject();out.insert(o["id"].toString(),o);}return out;}
QString employee(const QJsonObject &task,const Index &bindings,const Index &assignments){
    // 历史按派发快照归属；无快照的待派发任务才读取当前任职，不将共享执行实例合并成员工。
    const auto member=task["executionSnapshot"].toObject()["member"].toString();
    if(!member.isEmpty())return member;
    // 已开始的旧任务没有冻结身份时保留未知，禁止按后来改动的任职追溯归属。
    if(task["state"]!=0 && task["state"]!=1)return {};
    return assignments.value(bindings.value(task["binding"].toString())["assignment"].toString())["memberId"].toString();
}
QHash<QString,int> reviewLimits(const QJsonObject &data){QHash<QString,int> limits;for(const auto &v:data["requirementFlows"].toArray()){const auto flow=v.toObject();for(const auto &w:flow["planning"].toArray())limits.insert(w.toString(),flow["minScore"].toInt());}return limits;}
QVariantMap taskRow(const QJsonObject &task,const Index &bindings,const Index &members,const QHash<QString,int> &limits){
    bool rework=task["state"]==4 && task["kind"]==2 && task["reviewDecision"]==2;
    if(task["state"]==4){const auto key=task["plan"].toObject()["key"].toString();QString error;
        if(key=="validation")rework=rework || orchestration::requirementVerdict(task["result"].toString(),false,&error)["decision"]!=1;
        if(key=="review" && limits.contains(task["workflow"].toString())){const auto verdict=orchestration::requirementVerdict(task["result"].toString(),true,&error);rework=rework || verdict.isEmpty() || verdict["decision"]!=1 || verdict["score"].toInt()<limits.value(task["workflow"].toString());}
    }
    const auto binding=bindings.value(task["binding"].toString());
    return {{"rework",rework?1:0},{"id",task["id"].toString()},{"title",task["plan"].toObject()["goal"].toString().isEmpty()?task["title"].toString():task["plan"].toObject()["goal"].toString().simplified().left(80)+" · "+task["title"].toString()},{"project",task["project"].toString()},
        {"workflow",task["workflow"].toString()},{"run",task["run"].toString()},{"state",task["state"].toInt()},
        {"assignment",binding["assignment"].toString()},{"session",binding["session"].toString()},
        {"member",members.value(task["executionSnapshot"].toObject()["member"].toString())["name"].toString()},
        {"createdAt",task["createdAt"].toString()},{"updatedAt",task["updatedAt"].toString()}};
}
}
QVariantList TeamRuntime::employeeOverview(const QString &project,const QString &team) {
    m_directory.reload();
    const auto configuration=QJsonObject::fromVariantMap(m_directory.data());const auto members=index(configuration,"members"),positions=index(configuration,"positions"),teams=index(configuration,"teams"),assignments=index(configuration,"assignments"),bindings=index(m_data,"bindings");
    QHash<QString,int> counts,active;QHash<QString,QJsonObject> latest;
    for(const auto &v:m_data["tasks"].toArray()){const auto t=v.toObject();if((!project.isEmpty() && t["project"]!=project) || !m_host.chat.projects()->catalog.find(t["project"].toString()))continue;const auto member=employee(t,bindings,assignments);++counts[member];if(t["state"]==2 || t["state"]==3)++active[member];if(t["updatedAt"].toString()>latest.value(member)["updatedAt"].toString())latest[member]=t;}
    QVariantList rows;for(auto i=members.cbegin();i!=members.cend();++i){const auto m=i.value();if(!team.isEmpty() && m["teamId"]!=team)continue;
        if(!project.isEmpty()){bool associated=counts.value(i.key())>0;for(const auto &v:configuration["bindings"].toArray()){const auto b=v.toObject();if(b["teamId"]==m["teamId"] && b["projectId"]==project)associated=true;}if(!associated)continue;}
        rows.append(QVariantMap{{"id",i.key()},{"name",m["name"].toString()},{"team",m["teamId"].toString()},{"teamName",teams.value(m["teamId"].toString())["name"].toString()},{"position",positions.value(m["positionId"].toString())["name"].toString()},{"count",counts.value(i.key())},{"active",active.value(i.key())},{"latestTitle",latest.value(i.key())["title"].toString()}});
    }
    std::sort(rows.begin(),rows.end(),[](const QVariant &a,const QVariant &b){return a.toMap()["name"].toString()<b.toMap()["name"].toString();});return rows;
}
QVariantMap TeamRuntime::employeeTasks(const QString &member,const QString &project,const QString &before) {
    m_directory.reload();if(!m_directory.error().isEmpty())return {{"error",m_directory.error()}};
    const auto configuration=QJsonObject::fromVariantMap(m_directory.data());const auto members=index(configuration,"members"),assignments=index(configuration,"assignments"),bindings=index(m_data,"bindings");
    if(!members.contains(member))return {{"error",QStringLiteral("数字员工不存在。")}};
    QList<QJsonObject> tasks;for(const auto &v:m_data["tasks"].toArray()){const auto t=v.toObject();if(employee(t,bindings,assignments)==member && (project.isEmpty() || t["project"]==project) && m_host.chat.projects()->catalog.find(t["project"].toString()))tasks.append(t);}
    std::sort(tasks.begin(),tasks.end(),[](const QJsonObject &a,const QJsonObject &b){return a["createdAt"]==b["createdAt"]?a["id"].toString()>b["id"].toString():a["createdAt"].toString()>b["createdAt"].toString();});
    int start=0;if(!before.isEmpty()){while(start<tasks.size() && tasks[start]["id"]!=before)++start;if(start==tasks.size())return {{"error",QStringLiteral("工作历史位置已变化，请重新加载。")}};++start;}
    const auto limits=reviewLimits(m_data);
    QVariantList rows;for(int i=start;i<tasks.size() && i<start+20;++i){auto row=taskRow(tasks[i],bindings,members,limits);row["memberId"]=member;row["member"]=members.value(member)["name"].toString();rows.append(row);}
    QVariantMap current;for(const auto &task:tasks)if(task["state"]==2 || task["state"]==3){current=taskRow(task,bindings,members,limits);break;}
    if(current.isEmpty())for(const auto &task:tasks)if(task["state"]==0 || task["state"]==1){current=taskRow(task,bindings,members,limits);break;}
    return {{"current",current},{"items",rows},{"next",start+rows.size()<tasks.size() && !rows.isEmpty()?rows.last().toMap()["id"].toString():QString{}}};
}
QVariantMap TeamRuntime::employeeTaskDetails(const QString &member,const QString &taskId,const QString &after) {
    m_directory.reload();if(!m_directory.error().isEmpty())return {{"error",m_directory.error()}};
    const auto configuration=QJsonObject::fromVariantMap(m_directory.data());const auto members=index(configuration,"members"),assignments=index(configuration,"assignments"),bindings=index(m_data,"bindings");const auto task=runtime_detail::find(m_data,"tasks",taskId);
    if(!members.contains(member) || task.isEmpty() || employee(task,bindings,assignments)!=member || !m_host.chat.projects()->catalog.find(task["project"].toString()))return {{"error",QStringLiteral("此执行不属于所选数字员工。")}};
    const auto binding=bindings.value(task["binding"].toString());if(binding.isEmpty() || binding["project"]!=task["project"])return {{"error",QStringLiteral("员工执行会话归属不匹配。")}};
    auto row=taskRow(task,bindings,members,reviewLimits(m_data));row["memberId"]=member;row["member"]=members.value(member)["name"].toString();
    const auto source=task["result"].toString(),digest=QString::fromLatin1(QCryptographicHash::hash(source.toUtf8(),QCryptographicHash::Sha256).toHex());
    QVariantMap document;QVariantList files;
    if(task["state"]==4 && !source.isEmpty()) {const auto outputs=orchestration::nodeOutputs(runtime_detail::rootPath(),taskId,digest);document={{"id",taskId},{"title",task["plan"].toObject()["goal"].toString().isEmpty()?task["title"].toString():task["plan"].toObject()["goal"].toString().simplified().left(80)+" · "+task["title"].toString()},{"source",source},{"digest",digest},{"outputs",outputs.toVariantMap()}};for(const auto &v:outputs["items"].toArray()){auto file=v.toObject().toVariantMap();file["directory"]=QFileInfo(QUrl(file["url"].toString()).toLocalFile()).canonicalPath();files.append(file);}}
    QString error;QJsonObject conversation;if(!task["run"].toString().isEmpty())conversation=m_host.chat.conversationRunSnapshot(binding["session"].toString(),task["run"].toString(),after,&error);
    return {{"task",row},{"document",document},{"files",files},{"conversation",conversation.toVariantMap()},{"conversationError",error},{"session",binding["session"].toString()}};
}
}
