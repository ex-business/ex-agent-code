#include "acquisition.h"
#include "git_acquisition.h"
#include "package.h"
#include "plugins/plugin_lifecycle/plugin_manager.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <QUuid>
#include <QtConcurrent>
namespace exagent::plugins {
Acquisition::Acquisition(Manager &manager)
    : QObject(&manager), m_manager(manager) {
  m_root = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) +
           "/plugins";
  m_file = m_root + "/catalogs.json";
  m_config = {{"version", 1}, {"sources", QJsonArray{}}};
  QFile file(m_file);
  if (file.exists() || QFileInfo(m_file).isSymLink()) {
    if (QFileInfo(m_file).isSymLink() || !file.open(QIODevice::ReadOnly) ||
        file.size() > 128 * 1024)
      m_valid = false;
    else {
      m_config = QJsonDocument::fromJson(file.readAll()).object();
      if (m_config["version"] != 1 || !m_config["sources"].isArray() ||
          m_config["sources"].toArray().size() > 16)
        m_valid = false;
    }
  }
  QSet<QString> ids;
  for (auto v : m_config["sources"].toArray()) {
    auto row = v.toObject();
    if (!ipc::identifier(row["id"].toString()) ||
        ids.contains(row["id"].toString()) ||
        !allowedCatalogUrl(row["url"].toString()) ||
        row["name"].toString().isEmpty() || row["name"].toString().size() > 80)
      m_valid = false;
    ids.insert(row["id"].toString());
  }
  const QList<QPair<QString, QSet<QString>>> methods{
      {"sources", {}},
      {"add-source", {"name", "url"}},
      {"browse", {"source"}},
      {"acquire", {"kind", "url", "commit", "source", "item"}},
      {"acquisition", {"id"}},
      {"cancel-acquisition", {"id"}}};
  for (auto pair : methods)
    manager.host().add(
        "plugins." + pair.first, pair.second,
        [this, action = pair.first](const QJsonObject &p, QString *e) {
          return execute(action, p, e);
        });
}
Acquisition::~Acquisition() {
  for (auto reply : m_replies)
    if (reply) {
      disconnect(reply, nullptr, this, nullptr);
      reply->abort();
    }
  for (auto job : m_jobs)
    if (job) {
      disconnect(job, nullptr, this, nullptr);
      job->cancel();
    }
}
bool Acquisition::persist(QString *error) {
  if (!m_valid || QFileInfo(m_file).isSymLink() || !QDir().mkpath(m_root) ||
      QFileInfo(m_root).canonicalFilePath() != m_root ||
      !QFile::setPermissions(m_root, QFile::ReadOwner | QFile::WriteOwner |
                                         QFile::ExeOwner)) {
    *error = QStringLiteral("插件目录源无法安全保存。");
    return false;
  }
  QSaveFile file(m_file);
  file.setDirectWriteFallback(false);
  auto bytes = QJsonDocument(m_config).toJson(QJsonDocument::Compact);
  if (!file.open(QIODevice::WriteOnly) ||
      !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner) ||
      file.write(bytes) != bytes.size() || !file.commit()) {
    *error = QStringLiteral("目录源保存失败，原记录保留。");
    return false;
  }
  return true;
}
void Acquisition::record(QString id, int state, QJsonObject result,
                         QString error) {
  m_requests[id] = {
      {"id", id}, {"state", state}, {"result", result}, {"error", error}};
  while (m_requests.size() > 50) {
    bool removed = false;
    for (auto key : m_requests.keys())
      if (key != id && m_requests[key]["state"].toInt() >= AcquireCompleted) {
        m_requests.remove(key);
        removed = true;
        break;
      }
    if (!removed)
      break;
  }
}
QJsonObject Acquisition::execute(const QString &a, const QJsonObject &p,
                                 QString *error) {
  if (!m_valid) {
    *error = QStringLiteral("插件市场源配置损坏，未改动原数据。");
    return {};
  }
  if (a == "sources")
    return {{"items", m_config["sources"]}};
  if (a == "acquisition") {
    if (!m_requests.contains(p["id"].toString())) {
      *error = QStringLiteral("获取请求不存在或已过期，候选数据仍保留。");
      return {};
    }
    return m_requests.value(p["id"].toString());
  }
  if (a == "cancel-acquisition") {
    auto key = p["id"].toString();
    if (!m_requests.contains(key)) {
      *error = QStringLiteral("获取请求不存在或已过期。");
      return {};
    }
    // 已提交的安装不能假称撤销；关闭页面不自动卸载或删除已保留的插件。
    if (m_requests.value(key)["state"].toInt() >= AcquireCompleted)
      return {{"cancelled", 0}, {"state", m_requests.value(key)["state"]}};
    if (m_installing.contains(key)) {
      m_cancelled.insert(key);
      record(key, AcquireCancelled, {},
             QStringLiteral("安装已取消；已经冻结的候选仍保留，未启用代码。"));
    }
    if (m_replies.value(key)) {
      m_replies[key]->setProperty("cancelled", true);
      m_replies[key]->abort();
    }
    if (m_jobs.value(key)) {
      m_jobs[key]->setProperty("cancelled", true);
      m_jobs[key]->cancel();
    }
    return {{"cancelled", 1}};
  }
  if (a == "add-source") {
    auto name = p["name"].toString(), url = p["url"].toString();
    if (name.trimmed().isEmpty() || name.size() > 80 ||
        !allowedCatalogUrl(url)) {
      *error = QStringLiteral(
          "目录源须使用无凭据的HTTPS地址，或显式回环HTTP开发服务。");
      return {};
    }
    auto before = m_config;
    auto sources = m_config["sources"].toArray();
    if (sources.size() >= 16) {
      *error = QStringLiteral("最多配置16个插件目录源。");
      return {};
    }
    for (auto v : sources)
      if (v.toObject()["url"] == url) {
        *error = QStringLiteral("此目录源已存在。");
        return {};
      }
    QJsonObject row{{"id", ipc::newId()}, {"name", name}, {"url", url}};
    sources.append(row);
    m_config["sources"] = sources;
    if (!persist(error)) {
      m_config = before;
      return {};
    }
    return row;
  }
  if (a == "browse") {
    QJsonObject source;
    for (auto v : m_config["sources"].toArray())
      if (v.toObject()["id"] == p["source"])
        source = v.toObject();
    if (source.isEmpty() ||
        m_replies.size() + m_jobs.size() + m_installing.size() >= 2) {
      *error = QStringLiteral("目录源不存在或获取队列繁忙。");
      return {};
    }
    auto id = ipc::newId();
    record(id, AcquireQueued);
    browse(id, source);
    return {{"request", id}, {"state", AcquireQueued}};
  }
  // 获取只产生待检查的候选目录，不替代版本授权，也不会启用或执行插件。
  if (a == "acquire") {
    QString url = p["url"].toString(), commit = p["commit"].toString();
    QJsonObject selected;
    if (!ipc::integer(p["kind"], 1, 2) ||
        m_replies.size() + m_jobs.size() + m_installing.size() >= 2) {
      *error =
          QStringLiteral("获取类型须为1 Git或2目录项，且最多两个并发请求。");
      return {};
    }
    if (p["kind"].toInt() == 2) {
      auto index = m_indexes.value(p["source"].toString());
      for (auto v : index["items"].toArray()) {
        auto row = v.toObject();
        if (row["id"].toString() + '@' + row["version"].toString() ==
            p["item"].toString())
          selected = row;
      }
      if (selected.isEmpty()) {
        *error = QStringLiteral("请先浏览目录源并选择具体版本。");
        return {};
      }
      url = selected["git"].toString();
      commit = selected["commit"].toString();
    }
    if (!allowedGitUrl(url, true) ||
        !QRegularExpression("^[a-f0-9]{40}([a-f0-9]{24})?$")
             .match(commit)
             .hasMatch()) {
      *error = QStringLiteral("Git地址或固定提交无效。");
      return {};
    }
    auto id = ipc::newId();
    auto job =
        new GitAcquisition(m_root + "/incoming/" + id, url, commit, this);
    m_jobs[id] = job;
    record(id, AcquireQueued);
    connect(job, &GitAcquisition::progress, this,
            [this, id](const QString &text) {
              record(id, AcquireRunning, {{"progress", text}});
            });
    connect(job, &GitAcquisition::finished, this,
            [this, id, job, selected](QJsonObject result, QString reason) {
              if (reason.isEmpty() && !selected.isEmpty()) {
                auto manifest = result["manifest"].toObject();
                if (result["hash"] != selected["hash"] ||
                    manifest["id"] != selected["id"] ||
                    manifest["version"] != selected["version"])
                  reason = QStringLiteral(
                      "目录项与Git实际内容不一致，未安装或执行代码。");
              }
              record(id,
                     job->property("cancelled").toBool() ? AcquireCancelled
                     : reason.isEmpty()                  ? AcquireCompleted
                                                         : AcquireFailed,
                     result, reason);
              m_jobs.remove(id);
              job->deleteLater();
            });
    job->start();
    return {{"request", id}, {"state", AcquireQueued}};
  }
  *error = QStringLiteral("未知获取操作。");
  return {};
}
QJsonObject Acquisition::install(const QString &action,
                                 const QString &directory,
                                 const QJsonObject &manifest, QString *error) {
  if (m_jobs.size() + m_replies.size() + m_installing.size() >= 2) {
    *error = QStringLiteral("插件安装队列繁忙，请等待已有请求。");
    return {};
  }
  const auto id = ipc::newId();
  m_installing.insert(id);
  record(id, AcquirePreparing);
  auto watcher = new QFutureWatcher<QJsonObject>(this);
  connect(
      watcher, &QFutureWatcher<QJsonObject>::finished, this,
      [this, watcher, id, action, manifest] {
        auto result = watcher->result();
        watcher->deleteLater();
        m_installing.remove(id);
        if (m_cancelled.remove(id))
          return;
        if (!result["ok"].toBool()) {
          record(id, AcquireFailed, {}, result["error"].toString());
          return;
        }
        auto response = m_manager.operate(
            action, {{"directory", packageDirectory(manifestHash(manifest))}});
        record(id,
               response.value("ok").toBool() ? AcquireCompleted : AcquireFailed,
               QJsonObject::fromVariantMap(response.value("result").toMap()),
               response.value("error").toString());
      });
  watcher->setFuture(QtConcurrent::run([directory, manifest] {
    QString error;
    bool ok = freezePackage(directory, manifest, &error);
    return QJsonObject{{"ok", ok}, {"error", error}};
  }));
  return {{"request", id}, {"state", AcquirePreparing}};
}
void Acquisition::browse(const QString &id, const QJsonObject &source) {
  QNetworkRequest request(QUrl(source["url"].toString()));
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                       QNetworkRequest::ManualRedirectPolicy);
  request.setTransferTimeout(5000);
  auto reply = m_network.get(request);
  m_replies[id] = reply;
  auto bytes = std::make_shared<QByteArray>();
  connect(reply, &QNetworkReply::readyRead, this, [reply, bytes] {
    *bytes += reply->readAll();
    if (bytes->size() > 262144)
      reply->abort();
  });
  connect(
      reply, &QNetworkReply::finished, this, [this, id, source, reply, bytes] {
        *bytes += reply->readAll();
        QString error;
        QJsonObject result;
        if (reply->error() != QNetworkReply::NoError ||
            reply->attribute(QNetworkRequest::HttpStatusCodeAttribute)
                    .toInt() != 200 ||
            bytes->size() > 262144)
          error = QStringLiteral("目录源请求失败、重定向或响应超过256KiB。");
        else {
          result = QJsonDocument::fromJson(*bytes).object();
          if (result["version"] != 1 || !result["items"].isArray() ||
              result["items"].toArray().size() > 256)
            error = QStringLiteral("插件目录格式无效。");
          QSet<QString> keys;
          for (auto v : result["items"].toArray()) {
            auto row = v.toObject();
            auto key = row["id"].toString() + '@' + row["version"].toString();
            if (row.size() != 6 ||
                !QRegularExpression("^[a-z][a-z0-9-]{0,63}$")
                     .match(row["id"].toString())
                     .hasMatch() ||
                !QRegularExpression("^[0-9]{1,9}\\.[0-9]{1,9}\\.[0-9]{1,9}$")
                     .match(row["version"].toString())
                     .hasMatch() ||
                keys.contains(key) || row["name"].toString().isEmpty() ||
                row["name"].toString().size() > 120 ||
                !allowedGitUrl(row["git"].toString(),
                               loopbackCatalog(source["url"].toString())) ||
                !QRegularExpression("^[a-f0-9]{40}([a-f0-9]{24})?$")
                     .match(row["commit"].toString())
                     .hasMatch() ||
                !QRegularExpression("^[a-f0-9]{64}$")
                     .match(row["hash"].toString())
                     .hasMatch())
              error = QStringLiteral("插件目录项、固定提交或内容摘要无效。");
            keys.insert(key);
          }
        }
        if (error.isEmpty())
          m_indexes[source["id"].toString()] = result;
        record(id,
               reply->property("cancelled").toBool() ? AcquireCancelled
               : error.isEmpty()                     ? AcquireCompleted
                                                     : AcquireFailed,
               result, error);
        m_replies.remove(id);
        reply->deleteLater();
      });
}
} // namespace exagent::plugins
