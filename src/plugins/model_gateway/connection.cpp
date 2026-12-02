#include "connection.h"
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QSet>
#ifdef Q_OS_UNIX
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
namespace exagent::gateway {
bool validate(const QJsonObject &c, QString *error) {
  const QSet<QString> fields{"version",     "protocol", "provider", "baseUrl",
                             "development", "images",   "tools"};
  for (auto it = c.begin(); it != c.end(); ++it)
    if (!fields.contains(it.key())) {
      *error =
          QStringLiteral("模型连接包含未知字段，不保存密钥或扩展认证字段。");
      return false;
    }
  const auto url = QUrl(c["baseUrl"].toString(), QUrl::StrictMode);
  const auto provider = c["provider"].toString();
  const bool local =
      c["development"] == 1 && QHostAddress(url.host()).isLoopback();
  if (c["version"] != 1 || c["protocol"] != 1 ||
      (provider != "google" && provider != "xai" && provider != "custom") ||
      !url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty() ||
      url.hasQuery() || url.hasFragment() ||
      (url.scheme() != "https" && !(local && url.scheme() == "http")) ||
      c["baseUrl"].toString().size() > 2048 ||
      (c["development"] != 0 && c["development"] != 1) ||
      (c["images"] != 0 && c["images"] != 1) ||
      (c["tools"] != 0 && c["tools"] != 1)) {
    *error = QStringLiteral(
        "模型连接配置无效；正式连接需要不含认证信息的 HTTPS 地址。");
    return false;
  }
  return true;
}
QUrl endpoint(const QJsonObject &c) {
  QUrl url(c["baseUrl"].toString());
  auto path = url.path();
  if (!path.endsWith('/'))
    path += '/';
  url.setPath(path + "chat/completions");
  return url;
}
QByteArray credential(const QString &path, QString *error) {
  const QFileInfo info(path);
  // 不继承进程的 OpenAI 密钥；每个第三方连接必须明确指定私有凭据。
  if (!info.isAbsolute() || info.isSymLink() || !info.isFile() ||
      info.size() > 65536 ||
      (info.permissions() &
       (QFileDevice::ReadGroup | QFileDevice::WriteGroup |
        QFileDevice::ReadOther | QFileDevice::WriteOther))) {
    *error = QStringLiteral("请指定权限为 600 的私有模型凭据文件绝对路径。");
    return {};
  }
  QFile file(path);
#ifdef Q_OS_UNIX
  // 校验与读取使用同一个文件描述符，防止替换路径后读取链接或阻塞设备。
  const int fd = ::open(QFile::encodeName(path).constData(),
                        O_RDONLY | O_CLOEXEC | O_NONBLOCK | O_NOFOLLOW);
  struct stat metadata {};
  if (fd < 0) {
    *error = QStringLiteral("模型凭据文件无法读取。");
    return {};
  }
  if (::fstat(fd, &metadata) != 0 || !S_ISREG(metadata.st_mode) ||
      metadata.st_size > 65536 || (metadata.st_mode & (S_IRWXG | S_IRWXO)) ||
      !file.open(fd, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) {
    ::close(fd);
    *error = QStringLiteral("模型凭据必须是私有普通文件。");
    return {};
  }
#else
  if (!file.open(QIODevice::ReadOnly)) {
    *error = QStringLiteral("模型凭据文件无法读取。");
    return {};
  }
#endif
  auto bytes = file.read(65537);
  QByteArray key;
  for (auto line : bytes.split('\n')) {
    line = line.trimmed();
    if (!line.startsWith("MODEL_API_KEY="))
      continue;
    key = line.mid(14).trimmed();
    if (key.size() > 1 && ((key.front() == '"' && key.back() == '"') ||
                           (key.front() == '\'' && key.back() == '\'')))
      key = key.mid(1, key.size() - 2);
    break;
  }
  bytes.fill(0);
  bool safe = key.size() >= 20 && key.size() <= 4096;
  for (const auto ch : key)
    if (ch <= 32 || ch >= 127)
      safe = false;
  if (!safe) {
    key.fill(0);
    *error = QStringLiteral("凭据文件缺少有效 MODEL_API_KEY。");
    return {};
  }
  return key;
}
} // namespace exagent::gateway
