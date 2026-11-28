#pragma once
#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <QTimer>
namespace exagent::plugins {
class GitAcquisition final : public QObject {
  Q_OBJECT
public:
  GitAcquisition(QString root, QString url, QString commit,
                 QObject *parent = nullptr);
  ~GitAcquisition() override;
  void start();
  void cancel();
signals:
  void finished(QJsonObject result, QString error);
  void progress(QString text);

private:
  void run(QStringList, int limit);
  void step();
  void fail(QString);
  void monitor();
  void kill();
  QString m_root, m_url, m_commit, m_git, m_candidate;
  QProcess m_process;
  QTimer m_timeout, m_monitor;
  QByteArray m_output;
  int m_stage = 0, m_limit = 0, m_file = 0;
  QStringList m_files;
  QJsonObject m_manifest;
  bool m_done = false;
};
bool allowedGitUrl(const QString &, bool local);
bool allowedCatalogUrl(const QString &);
bool loopbackCatalog(const QString &);
} // namespace exagent::plugins
