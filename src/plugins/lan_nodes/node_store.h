#pragma once
#include <QJsonObject>
#include <QLockFile>
#include <memory>
namespace exagent::lan {
class Store final {
  public:
    Store();
    QString root() const { return m_root; }
    bool ready() const { return m_error.isEmpty() && bool(m_lock); }
    QString error() const { return m_error; }
    QJsonObject read() const { return m_data; }
    bool save(const QJsonObject &, QString *);

  private:
    bool valid(const QJsonObject &) const;
    QString m_root, m_error;
    QJsonObject m_data;
    std::unique_ptr<QLockFile> m_lock;
};
} // namespace exagent::lan
