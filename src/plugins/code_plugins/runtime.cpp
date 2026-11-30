#include "runtime.h"
#include "plugins/plugin_lifecycle/plugin_manager.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>
namespace exagent::plugins {
Runtime::Runtime(Manager &m, QObject *parent) : QObject(parent), m_manager(m) {
  m_root = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) +
           "/plugins/requests";
  connect(&m, &Manager::changed, this, [this] {
    for (auto key : m_workers.keys()) {
      QString error;
      auto worker = m_workers.value(key);
      auto queue = m_queues.value(key);
      QString hash;
      if (!m_active.value(key).isEmpty())
        hash = m_records.value(m_active.value(key))["hash"].toString();
      else if (!queue.isEmpty())
        hash = m_records.value(queue.first())["hash"].toString();
      else
        hash = worker ? worker->property("pluginHash").toString() : QString{};
      if (m_manager.authorized(key, hash, &error).isEmpty())
        stopPlugin(key, QStringLiteral("插件已禁用、撤销授权或版本变化。"));
    }
  });
}
Runtime::~Runtime() {
  m_closing = true;
  for (auto id : m_workers.keys())
    stopPlugin(id, QStringLiteral("宿主退出，命令未自动重放。"));
}
bool Runtime::write(QJsonObject row) {
  const auto id = row["id"].toString();
  if (!ipc::identifier(id) || QFileInfo(m_root).isSymLink() ||
      !QDir().mkpath(m_root) ||
      QFileInfo(m_root).canonicalFilePath() != m_root ||
      !QFile::setPermissions(m_root, QFile::ReadOwner | QFile::WriteOwner |
                                         QFile::ExeOwner))
    return false;
  auto path = m_root + '/' + id + ".json";
  auto bytes = QJsonDocument(row).toJson(QJsonDocument::Compact);
  if (QFileInfo(path).isSymLink() || bytes.size() > 128 * 1024)
    return false;
  QSaveFile f(path);
  f.setDirectWriteFallback(false);
  if (!f.open(QIODevice::WriteOnly) ||
      !f.setPermissions(QFile::ReadOwner | QFile::WriteOwner) ||
      f.write(bytes) != bytes.size() || !f.commit())
    return false;
  m_records[id] = row;
  while (m_records.size() > 128) {
    bool removed = false;
    for (auto key : m_records.keys())
      if (m_records[key]["state"].toInt() >= Completed) {
        m_records.remove(key);
        removed = true;
        break;
      }
    if (!removed)
      break;
  }
  if (!m_closing)
    emit requestChanged(id);
  return true;
}
QJsonObject Runtime::request(const QString &id, QString *error) {
  if (!ipc::identifier(id)) {
    *error = QStringLiteral("插件请求ID无效。");
    return {};
  }
  if (m_records.contains(id)) {
    auto row = m_records.value(id);
    row.remove("_params");
    return row;
  }
  QFile file(m_root + '/' + id + ".json");
  if (QFileInfo(file).isSymLink() || !file.open(QIODevice::ReadOnly) ||
      file.size() > 128 * 1024) {
    *error = QStringLiteral("插件请求不存在或无法安全读取。");
    return {};
  }
  auto row = QJsonDocument::fromJson(file.readAll()).object();
  if (row["id"] != id || !ipc::integer(row["state"], Queued, Cancelled)) {
    *error = QStringLiteral("插件请求记录损坏。");
    return {};
  }
  if (row["state"].toInt() < Completed) {
    row["state"] = Uncertain;
    row["error"] = QStringLiteral(
        "上次宿主中的命令已中断，未自动重放。请核对宿主副作用。");
    if (!write(row)) {
      *error = QStringLiteral("无法保存中断核对状态，原记录保留。");
      return {};
    }
  }
  return row;
}
QJsonObject Runtime::status() const {
  QJsonArray items;
  for (auto id : m_workers.keys()) {
    auto worker = m_workers.value(id);
    items.append(QJsonObject{{"id", id},
                             {"pid", worker ? double(worker->pid()) : 0},
                             {"queued", m_queues.value(id).size()},
                             {"active", m_active.value(id)}});
  }
  return {{"items", items}};
}
QJsonObject Runtime::submit(const QString &id, const QString &hash,
                            const QString &command, const QJsonObject &params,
                            QString *error) {
  auto manifest = m_manager.authorized(id, hash, error);
  if (manifest.isEmpty())
    return {};
  bool found = false;
  for (auto v : manifest["commands"].toArray())
    if (v.toObject()["id"] == command)
      found = true;
  if (!found ||
      QJsonDocument(params).toJson(QJsonDocument::Compact).size() > 32768 ||
      m_queues.value(id).size() >= 8 ||
      (!m_workers.contains(id) && m_workers.size() >= 4)) {
    *error = QStringLiteral("命令未声明、参数过大或worker队列已满。");
    return {};
  }
  const auto key = ipc::newId();
  QJsonObject row{{"id", key},
                  {"plugin", id},
                  {"hash", hash},
                  {"command", command},
                  {"state", Queued},
                  {"createdAt",
                   QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)},
                  {"effectPossible", 0}};
  if (!write(row)) {
    *error = QStringLiteral("无法持久化插件请求，未执行代码。");
    return {};
  }
  // 参数仅保留在当前进程，日志不自动保存用户输入中的敏感字段。
  m_records[key]["_params"] = params;
  m_queues[id].append(key);
  if (!m_workers.value(id)) {
    auto worker = new WorkerSession(
        manifest,
        [this, id, hash](const QString &method, const QJsonObject &p,
                         QString *e) { return call(id, hash, method, p, e); },
        this);
    worker->setProperty("pluginHash", hash);
    m_workers[id] = worker;
    connect(worker, &WorkerSession::initialized, this,
            [this, id] { pump(id); });
    connect(worker, &WorkerSession::completed, this,
            [this, id](const QString &job, QJsonObject result, QString reason,
                       bool effect) {
              settle(job, result, reason, effect);
              m_active.remove(id);
              QTimer::singleShot(0, this, [this, id] { pump(id); });
            });
    connect(worker, &WorkerSession::failed, this,
            [this, id, worker](const QString &reason) {
              if (m_workers.value(id) != worker)
                return;
              m_workers.remove(id);
              m_active.remove(id);
              for (auto job : m_queues.take(id))
                settle(job, {}, reason, false);
              worker->deleteLater();
            });
  } else
    QTimer::singleShot(0, this, [this, id] { pump(id); });
  return {{"request", key}, {"state", Queued}};
}
void Runtime::pump(const QString &id) {
  if (m_closing || m_active.contains(id) || m_queues.value(id).isEmpty() ||
      !m_workers.value(id) || !m_workers.value(id)->ready())
    return;
  auto key = m_queues.value(id).first();
  auto row = m_records.value(key);
  QString error;
  if (m_manager.authorized(id, row["hash"].toString(), &error).isEmpty()) {
    stopPlugin(id, error);
    return;
  }
  auto params = row.take("_params").toObject();
  row["state"] = Running;
  if (!write(row)) {
    stopPlugin(id, QStringLiteral("插件运行记录保存失败，未派发。"));
    return;
  }
  // worker未就绪时不消费队首，初始化完成后只派发一次。
  m_queues[id].removeFirst();
  m_active[id] = key;
  if (!m_workers.value(id)->invoke(key, row["command"].toString(), params)) {
    if (m_active.value(id) == key) {
      m_active.remove(id);
      settle(key, {}, QStringLiteral("插件调用未送达，未自动重放。"), false);
    }
  }
}
QJsonObject Runtime::call(const QString &plugin, const QString &hash,
                          const QString &method, const QJsonObject &params,
                          QString *error) {
  const auto job = m_active.value(plugin);
  auto row = m_records.value(job);
  if (job.isEmpty() || row["hash"] != hash ||
      m_manager.authorized(plugin, hash, error).isEmpty()) {
    if (error->isEmpty())
      *error = QStringLiteral("插件调用已不在活动版本内。");
    return {};
  }
  // 自身偏好读取不产生宿主副作用，失败时不应误判为待核对操作。
  if (method == "settings.read")
    return m_manager.invokeCapability(plugin, hash, method, params, error);
  row.remove("_params");
  row["effectPossible"] = 1;
  if (!write(row)) {
    *error = QStringLiteral("能力请求未落盘，未调用宿主。");
    return {};
  }
  return m_manager.invokeCapability(plugin, hash, method, params, error);
}
void Runtime::settle(const QString &id, QJsonObject result, QString error,
                     bool effect) {
  auto row = m_records.value(id);
  if (row.isEmpty() || row["state"].toInt() >= Completed)
    return;
  row.remove("_params");
  effect = effect || row["effectPossible"].toInt() == 1;
  row["state"] = error.isEmpty() ? Completed : effect ? Uncertain : Failed;
  row["result"] = result;
  row["error"] = error.left(4096);
  row["finishedAt"] =
      QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
  if (!write(row)) {
    row["state"] = Uncertain;
    row["error"] =
        QStringLiteral("插件完成记录未能落盘，请核对副作用，未自动重放。");
    m_records[id] = row;
    if (!m_closing)
      emit requestChanged(id);
    qWarning() << QStringLiteral("插件完成记录保存失败，请核对请求：") << id;
  }
}
void Runtime::stopPlugin(const QString &id, const QString &reason) {
  auto worker = m_workers.take(id);
  if (worker) {
    disconnect(worker, nullptr, this, nullptr);
    worker->stop();
    worker->deleteLater();
  }
  auto current = m_active.take(id);
  if (!current.isEmpty())
    settle(current, {}, reason, false);
  for (auto job : m_queues.take(id))
    settle(job, {}, reason, false);
}
} // namespace exagent::plugins
