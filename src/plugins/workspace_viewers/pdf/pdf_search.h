#pragma once
#include <QFutureWatcher>
#include <QObject>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>
#include <atomic>
#include <memory>
namespace exagent {
class WorkspacePdfSearch : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(QString token MEMBER m_token NOTIFY inputChanged)
  Q_PROPERTY(QVariantList results READ results NOTIFY changed)
  Q_PROPERTY(bool searching READ searching NOTIFY changed)
  Q_PROPERTY(QString message READ message NOTIFY changed)
public:
  explicit WorkspacePdfSearch(QObject *parent = nullptr);
  ~WorkspacePdfSearch() override;
  QVariantList results() const { return m_results; }
  bool searching() const { return m_busy; }
  QString message() const { return m_message; }
  Q_INVOKABLE void search(const QString &query, bool matchCase = false);
  Q_INVOKABLE void cancel();
signals:
  void inputChanged();
  void changed();

private:
  QString m_token, m_query, m_message;
  bool m_case = false, m_busy = false;
  QVariantList m_results;
  quint64 m_generation = 0, m_running = 0;
  std::shared_ptr<std::atomic_bool> m_cancel;
  QFutureWatcher<QVariantMap> m_job;
};
} // namespace exagent
