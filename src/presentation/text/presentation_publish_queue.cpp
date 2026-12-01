#include "presentation_publish_queue.h"
#include <QElapsedTimer>
#include <algorithm>

namespace exagent {
PresentationPublishQueue::PresentationPublishQueue(QObject *parent) : QObject(parent)
{
    m_clock.start();
    m_tick.setSingleShot(true);
    m_tick.setTimerType(Qt::PreciseTimer);
    m_tick.setInterval(16);
    connect(&m_tick, &QTimer::timeout, this, &PresentationPublishQueue::publish);
}
void PresentationPublishQueue::schedule(QObject *owner, int priority, std::function<void()> commit)
{
    if (!owner) return;
    // 同一槽位反复流式更新只替换待发布快照，不排队展示已过期的中间状态。
    auto found = std::find_if(m_pending.begin(), m_pending.end(), [owner](const auto &entry) { return entry.owner == owner; });
    if (found == m_pending.end()) m_pending.append({owner, priority, std::move(commit)});
    else { found->priority = priority; found->commit = std::move(commit); }
    // 空闲首批不额外等待一帧；只有连续积压才按16ms节奏分批，兼顾输入延迟和发布峰值。
    if (!m_publishing && !m_tick.isActive()) m_tick.start(int(qMax<qint64>(0, 16 - (m_clock.elapsed() - m_lastPublished))));
}
void PresentationPublishQueue::forget(QObject *owner)
{
    m_pending.removeIf([owner](const auto &entry) { return !entry.owner || entry.owner == owner; });
    if (m_pending.isEmpty()) m_tick.stop();
}
void PresentationPublishQueue::publish()
{
    m_publishing = true;
    QElapsedTimer elapsed; elapsed.start();
    int count = 0;
    // 2ms是批次软预算，单个Qt文本提交不能中途打断；另限每批两项，避免完成风暴。
    while (!m_pending.isEmpty() && count < 2 && (count == 0 || elapsed.nsecsElapsed() < 2000000)) {
        m_pending.removeIf([](const auto &entry) { return !entry.owner; });
        if (m_pending.isEmpty()) break;
        const auto best = std::max_element(m_pending.begin(), m_pending.end(), [](const auto &a, const auto &b) { return a.priority < b.priority; });
        auto entry = std::move(*best); m_pending.erase(best);
        if (entry.owner) { entry.commit(); ++count; }
    }
    if (count > 0) m_lastPublished = m_clock.elapsed();
    emit batchPublished(count, elapsed.nsecsElapsed() / 1000000.0);
    // 回调可同步触发其他块入队，统一在批次结束后恢复节奏，不能重入启动0ms定时器。
    m_publishing = false;
    if (!m_pending.isEmpty() && !m_tick.isActive()) m_tick.start(16);
}
}
