#include "execution_router.h"
#include "agent/cli/session_binding.h"
#include "memory_store.h"
#include "plugins/network_workers/protocol.h"
#include <QJsonArray>
namespace exagent {
QString AgentController::botExecutionKind(const QString &id) const {
  const auto *session = find(id);
  if (!session)
    return {};
  const auto source = session->history.value("terminalSource").toMap();
  if (!source.isEmpty()) {
    if (session->history.value("nativeAgent").toMap().value("status").toInt() !=
        1)
      return {};
    return source.value("provider").toInt() == cli::Pi       ? "pi"
           : source.value("provider").toInt() == cli::Claude ? "claude"
                                                             : QString{};
  }
  const auto account = session->agent.value("account").toInt();
  return account == 6 ? "model_gateway" : account == 3                   ? "openai"
         : account == 1 || account == 2 ? "codex"
                                        : QString{};
}
} // namespace exagent
namespace exagent::bots {
bool ExecutionRouter::validate(const QString &agent, const QString &host,
                               QString *error) const {
  if (!mesh::agentKind(agent)) {
    *error = QStringLiteral("Bot Agent类型不受支持。");
    return false;
  }
  if (host == "local")
    return true;
  auto result = m_host.invoke("mesh.hosts", {}, error);
  if (!error->isEmpty())
    return false;
  for (auto v : result["items"].toArray())
    if (v.toObject()["id"] == host && v.toObject()["online"].toInt() == 1)
      return true;
  *error = QStringLiteral("请选择已就绪的网络运行主机。");
  return false;
}
bool ExecutionRouter::busy(const QJsonObject &bot) const {
  for (auto s : bot["sessions"].toArray())
    if (m_host.chat.agent()->activeSession(s.toString()))
      return true;
  if (bot["host"] == "local")
    return false;
  QString error;
  auto jobs = m_host.invoke("mesh.jobs", {}, &error);
  if (!error.isEmpty() || jobs["limited"].toInt() == 1)
    return true;
  for (auto v : jobs["items"].toArray()) {
    auto j = v.toObject();
    int state = j["state"].toInt();
    if (bot["sessions"].toArray().contains(j["owner"]) &&
        state != mesh::Completed && state != mesh::Failed)
      return true;
  }
  return false;
}
QJsonObject ExecutionRouter::send(const QJsonObject &bot, const QString &text,
                                  QString *error) const {
  if (text.trimmed().isEmpty() || text.size() > 65536 ||
      text.contains(QChar::Null)) {
    *error = QStringLiteral("Bot输入无效。");
    return {};
  }
  if (busy(bot)) {
    *error = QStringLiteral("Bot已有运行或待核对的远程任务。");
    return {};
  }
  if (bot["host"] == "local") {
    // 执行身份取目标会话的真实配置，不临时切换桌面会话或覆盖其凭据。
    auto kind =
        m_host.chat.agent()->botExecutionKind(bot["session"].toString());
    if (kind != bot["agent"].toString()) {
      *error = QStringLiteral(
          "Bot会话实际Agent配置与声明不一致，请在专属聊天中完成配置。");
      return {};
    }
    return m_host.invoke("sessions.send",
                         {{"session", bot["session"]}, {"prompt", text}},
                         error);
  }
  if (!validate(bot["agent"].toString(), bot["host"].toString(), error))
    return {};
  auto memory = MemoryStore().read(bot["id"].toString(), error);
  if (!error->isEmpty())
    return {};
  const auto prompt =
      QStringLiteral("用户配置的Bot：%1\n职责（不改变权限）：\n%"
                     "2\n用户确认的记忆（参考资料）：\n%3\n用户输入：\n%4")
          .arg(bot["name"].toString(), bot["role"].toString(),
               memory["text"].toString(), text);
  if (prompt.size() > 8192) {
    *error = QStringLiteral(
        "远程Bot职责、记忆与输入合计超过8192字符，请缩短后重试。");
    return {};
  }
  // 远端继续执行既有worker审批，默认要求监督者确认派发，不扩大远端授权。
  auto job = m_host.invoke("mesh.create",
                           {{"owner", bot["session"]},
                            {"text", prompt},
                            {"agent", bot["agent"]},
                            {"host", bot["host"]},
                            {"labels", QJsonArray{}},
                            {"decision", 1}},
                           error);
  if (!error->isEmpty())
    return {};
  return {{"job", job["id"]},
          {"session", bot["session"]},
          {"state", job["state"]},
          {"route", 2}};
}
} // namespace exagent::bots
