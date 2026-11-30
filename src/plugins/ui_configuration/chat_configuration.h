#pragma once
#include <QJsonObject>
#include <QObject>
#include <QUrl>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>
class QQmlEngine;
class QJSEngine;
namespace exagent {
// 只管理白名单聊天显示参数，不导入账号、路径、脚本或业务权限。
class ChatConfiguration final : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_SINGLETON
  Q_PROPERTY(int revision READ revision NOTIFY changed)
  Q_PROPERTY(QString error READ error NOTIFY changed)
public:
  static ChatConfiguration *instance();
  static ChatConfiguration *create(QQmlEngine *, QJSEngine *);
  int revision() const { return m_data.value("revision").toInt(); }
  QString error() const { return m_error; }
  Q_INVOKABLE QVariantMap snapshot(const QString &project) const;
  Q_INVOKABLE bool apply(int scope, const QString &project,
                         const QVariantMap &values, int expected);
  Q_INVOKABLE bool removeProject(const QString &project, int expected);
  Q_INVOKABLE QVariantMap previewImport(const QUrl &file);
  Q_INVOKABLE bool exportConfig(const QUrl &file, int scope,
                                const QString &project);
  Q_INVOKABLE void reload();
  static QJsonObject defaults();
signals:
  void changing();
  void changed();

private:
  explicit ChatConfiguration(QObject *parent);
  bool save(QJsonObject next, int expected);
  bool failure(const QString &message);
  QString m_path, m_error;
  QJsonObject m_data;
  bool m_valid = false;
};
} // namespace exagent
