#pragma once
#include "plugins/workbench_control/control_host.h"
#include <QProcess>
namespace exagent::ssh {
class Service final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QObject* remote READ remote CONSTANT)
  public:
    explicit Service(control::Host &host);
    ~Service() override;
    QObject *remote() const {return m_remote;}
    QJsonObject profile(const QString &id)const{return host(id);}
    QJsonObject workspaceProfile(const QString &id) const { return workspace(id); }
    QString callRemote(const QJsonObject &h, QJsonObject p, std::function<void(const QJsonObject &, QString &)> done, QString *e) { return request(h,p,std::move(done),e); }
    Q_INVOKABLE QVariantMap operate(const QString &action, const QVariantMap &params = {});

  private:
    QJsonObject execute(const QString &action, const QJsonObject &params, QString *error);
    bool save(const QJsonObject &data, QString *error);
    QString request(const QJsonObject &host, QJsonObject params,
                    std::function<void(const QJsonObject &, QString &)> done, QString *error);
    QJsonObject host(const QString &id) const;
    QJsonObject workspace(const QString &id) const;
    control::Host &m_host;
    QString m_file, m_bridge;
    QJsonObject m_data;
    QHash<QString, QJsonObject> m_requests;
    QStringList m_finished;
    QHash<QString, QProcess *> m_processes;
    bool m_valid = true;
    QObject *m_remote = nullptr;
};
} // namespace exagent::ssh
