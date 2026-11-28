#include "provider.h"
#include <QCryptographicHash>
#include <QJsonDocument>
namespace exagent::tasklinks::remote {
std::unique_ptr<Provider> provider(Kind kind) {
  if (kind == PullRequest || kind == GithubIssue)
    return githubProvider();
  if (kind == LinearIssue)
    return linearProvider();
  if (kind == JiraIssue)
    return jiraProvider();
  return {};
}
Link scope(Kind kind, const QString &value) {
  QUrl url(value.trimmed(), QUrl::StrictMode);
  if (!url.isValid() || url.hasQuery() || url.hasFragment() ||
      url.authority() != url.host() || url.scheme() != "https")
    return {};
  auto root = url.toString(QUrl::StripTrailingSlash);
  auto link = parse(root + (kind == GithubIssue   ? "/issues/1"
                            : kind == LinearIssue ? "/issue/EX-1"
                            : kind == JiraIssue   ? "/browse/EX-1"
                                                  : ""));
  return link.kind == kind ? link : Link{};
}
Request base(const Link &link, const QString &path) {
  Request r;
  auto initial = lookup(link);
  r.network = initial.request;
  r.error = initial.error;
  auto url = r.network.url();
  url.setPath(path);
  url.setQuery({});
  r.network.setUrl(url);
  r.network.setRawHeader("User-Agent", "EX-Agent-Code");
  r.network.setTransferTimeout(12000);
  return r;
}
void jsonBody(Request &r, const QJsonObject &body, const QByteArray &method) {
  r.body = QJsonDocument(body).toJson(QJsonDocument::Compact);
  r.method = method;
  r.network.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
}
QString fingerprint(const QVariantMap &value) {
  QVariantMap identity;
  for (const auto &key :
       {"url", "title", "description", "updated", "remoteStateId", "headSha",
        "baseSha", "descriptionHash"})
    identity[key] = value.value(key);
  return QString::fromLatin1(
      QCryptographicHash::hash(
          QJsonDocument::fromVariant(identity).toJson(QJsonDocument::Compact),
          QCryptographicHash::Sha256)
          .toHex());
}
QVariantMap issue(const Link &link, const QString &title, const QString &body,
                  const QString &updated, const QString &remoteState,
                  const QString &status, int state) {
  return {{"url", link.url},
          {"kind", int(link.kind)},
          {"label", link.label},
          {"title", title.left(512)},
          {"description", body.left(65536)},
          {"descriptionTruncated", body.size() > 65536},
          {"updated", updated},
          {"remoteStateId", remoteState},
          {"statusLabel", status.left(128)},
          {"state", state}};
}
QString adfText(const QJsonValue &value, int depth) {
  if (depth > 24)
    return {};
  if (value.isString())
    return value.toString().left(65536);
  auto o = value.toObject();
  QString result = o["text"].toString();
  for (const auto &child : o["content"].toArray()) {
    result += adfText(child, depth + 1);
    auto type = child.toObject()["type"].toString();
    if (type == "paragraph" || type == "heading" || type == "listItem")
      result += '\n';
    if (result.size() > 65537) {
      result.truncate(65537);
      break;
    }
  }
  if (depth == 0 && result.endsWith('\n'))
    result.chop(1);
  return result;
}
QJsonObject adf(const QString &value) {
  QJsonArray paragraphs;
  for (const auto &line : value.split('\n')) {
    QJsonArray content;
    if (!line.isEmpty())
      content.append(QJsonObject{{"type", "text"}, {"text", line}});
    paragraphs.append(QJsonObject{{"type", "paragraph"}, {"content", content}});
  }
  return {{"type", "doc"}, {"version", 1}, {"content", paragraphs}};
}
} // namespace exagent::tasklinks::remote
