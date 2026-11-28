#pragma once
#include <QObject>
#include <QTimer>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>
namespace exagent {
class TaskReviewDraft : public QObject {
  Q_OBJECT
  QML_NAMED_ELEMENT(TaskReviewDraft)
  Q_PROPERTY(QString body READ body WRITE setBody NOTIFY changed)
  Q_PROPERTY(int event READ reviewEvent WRITE setEvent NOTIFY changed)
  Q_PROPERTY(QVariantList comments READ comments NOTIFY changed)
  Q_PROPERTY(QString error READ error NOTIFY changed)
  Q_PROPERTY(QString headSha READ headSha NOTIFY changed)
  Q_PROPERTY(bool submitted READ submitted NOTIFY changed)
  Q_PROPERTY(QString baseSha READ baseSha NOTIFY changed)
public:
  explicit TaskReviewDraft(QObject *parent = nullptr);
  ~TaskReviewDraft() override;
  QString body() const { return m_data.value("body").toString(); }
  int reviewEvent() const { return m_data.value("event", 1).toInt(); }
  QVariantList comments() const { return m_data.value("comments").toList(); }
  QString error() const { return m_error; }
  QString headSha() const { return m_head; }
  QString baseSha() const { return m_base; }
  bool submitted() const { return m_data.value("submitted").toInt() == 1; }
  Q_INVOKABLE void bind(const QString &url, const QString &headSha,
                        const QString &baseSha);
  void setBody(const QString &);
  void setEvent(int);
  Q_INVOKABLE bool addComment(const QString &path, int line, int side,
                              const QString &body);
  Q_INVOKABLE bool removeComment(int index);
  Q_INVOKABLE QVariantList commentLines(const QString &patch) const;
  Q_INVOKABLE void markSubmitted();
signals:
  void changed();

private:
  bool save();
  void schedule();
  QTimer m_save;
  QString m_key, m_head, m_base, m_error;
  QVariantMap m_data;
};
} // namespace exagent
