#pragma once
#include "plugins/workbench_control/control_host.h"
#include <QJsonArray>
#include <memory>
namespace exagent::plugins {
class Runtime;
class Acquisition;
class Manager final : public QObject {
  Q_OBJECT
  Q_PROPERTY(QString viewError READ viewError NOTIFY changed)
public:
  explicit Manager(control::Host &host);
  ~Manager() override;
  QJsonObject authorized(const QString &id, const QString &hash,
                         QString *error) const;
  QJsonObject invokeCapability(const QString &, const QString &,
                               const QString &, const QJsonObject &, QString *);
  Q_INVOKABLE QObject *createView(const QString &id, const QString &hash,
                                  const QString &panel);
  QString viewError() const { return m_viewError; }
  control::Host &host() const { return m_host; }
  Q_INVOKABLE QVariantMap operate(const QString &action,
                                  const QVariantMap &params = {});
signals:
  void changed();
  void codeRequestChanged(QString id);

private:
  QJsonObject execute(const QString &action, const QJsonObject &params,
                      QString *error);
  bool commit(const QJsonArray &entries, QString *error);
  QJsonObject inspect(const QString &directory, QString *error) const;
  control::Host &m_host;
  QString m_file, m_viewError;
  QJsonArray m_entries;
  bool m_valid = true;
  std::unique_ptr<Runtime> m_runtime;
  std::unique_ptr<Acquisition> m_acquisition;
};
} // namespace exagent::plugins
