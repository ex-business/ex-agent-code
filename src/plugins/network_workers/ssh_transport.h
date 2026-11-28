#pragma once
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <functional>
namespace exagent::mesh {
class Transport : public QObject {
public:
  using Callback = std::function<void(QJsonObject, QString)>;
  using QObject::QObject;
  virtual void call(const QJsonObject &, const QString &, const QJsonObject &,
                    Callback) = 0;
};
class SshTransport final : public Transport {
public:
  using Transport::Transport;
  ~SshTransport() override;
  void call(const QJsonObject &, const QString &, const QJsonObject &,
            Callback) override;

private:
  QHash<QProcess *, bool> m_processes;
};
} // namespace exagent::mesh
