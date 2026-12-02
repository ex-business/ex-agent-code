#include "team_runtime.h"
#include "plugins/network_workers/protocol.h"
#include "runtime_helpers.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QUuid>
namespace exagent::teams {
using namespace runtime_detail;
TeamRuntime::TeamRuntime(control::Host &host)
    : QObject(&host), m_host(host), m_directory(this), m_store(rootPath()),
      m_owner(rootPath() + "/owner.lock") {
    m_directory.setProjects(host.chat.projects());
    // 一个本地实例只由一个写宿主调度；进程重启先对账，不能因内存租约消失就重跑。
    if (!QFileInfo(rootPath()).isSymLink() && QDir().mkpath(rootPath()) && host.chat.projects()->writable()) {
        m_owner.setStaleLockTime(0);
        m_owner.tryLock(0);
    }
    host.chat.agent()->registerInputPolicy(
        "micro-team", this, [this](const ChatSession &s, int channel, QString &prompt, QString *error) {
            return input(s, channel, prompt, error);
        });
    connect(&m_timer, &QTimer::timeout, this, [this] { pump(); });
    m_timer.setInterval(1000);
    m_timer.start();
    reload();
}

void TeamRuntime::reload() {
    QString error;
    const auto data = m_store.read(&error);
    if (data != m_data || error != m_error) {
        m_data = data;
        m_error = error;
        emit changed();
    }
}

bool TeamRuntime::commit(const std::function<bool(QJsonObject &, QString *)> &change) {
    if (!writable()) {
        m_error = QStringLiteral("当前团队执行宿主只读，不能派发任务。");
        emit changed();
        return false;
    }
    const bool ok = m_store.update(change, &m_error);
    if (ok)
        m_data = m_store.read(&m_error);
    emit changed();
    return ok;
}
} // namespace exagent::teams
