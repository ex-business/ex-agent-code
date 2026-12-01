#pragma once
#include <QObject>
#include <QPointer>
#include <QElapsedTimer>
#include <QTimer>
#include <functional>

namespace exagent {
// 后台结果的GUI发布出口：同一对象只保留最新回调，不持有正文或延长界面对象生命周期。
class PresentationPublishQueue final : public QObject {
    Q_OBJECT
public:
    explicit PresentationPublishQueue(QObject *parent = nullptr);
    void schedule(QObject *owner, int priority, std::function<void()> commit);
    void forget(QObject *owner);
    int pendingCount() const { return int(m_pending.size()); }
signals:
    void batchPublished(int count, qreal milliseconds);
private:
    struct Entry { QPointer<QObject> owner; int priority; std::function<void()> commit; };
    void publish();
    QElapsedTimer m_clock;
    qint64 m_lastPublished = -16;
    bool m_publishing = false;
    QTimer m_tick;
    QList<Entry> m_pending;
};
}
