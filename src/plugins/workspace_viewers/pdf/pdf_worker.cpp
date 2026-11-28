#include "pdf_native.h"
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cstdio>
int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  QFile input, output, errors;
  if (!input.open(stdin, QIODevice::ReadOnly) ||
      !output.open(stdout, QIODevice::WriteOnly) ||
      !errors.open(stderr, QIODevice::WriteOnly))
    return 1;
  auto fail = [&](QString text) {
    errors.write(text.toUtf8());
    errors.flush();
    return 1;
  };
  const auto header = input.readLine(2 * 1024 * 1024 + 1);
  QJsonParseError parse;
  const auto params = QJsonDocument::fromJson(header, &parse).object();
  if (!header.endsWith('\n') || parse.error != QJsonParseError::NoError)
    return fail(QStringLiteral("PDF处理请求无效。"));
  QByteArray pdf;
  while (true) {
    const auto chunk = input.read(65536);
    if (chunk.isEmpty())
      break;
    pdf += chunk;
    if (pdf.size() > 64 * 1024 * 1024)
      return fail(QStringLiteral("原PDF超过64 MiB。"));
  }
  QByteArray result;
  QString error;
  if (params["operation"].toInt() == 1) {
    const auto notes = params["annotations"].toArray();
    if (notes.size() > 2000)
      return fail(QStringLiteral("批注数量超过限制。"));
    result = exagent::exportPdfAnnotations(pdf, notes.toVariantList(), &error);
  } else if (params["operation"].toInt() == 2) {
    const auto query = params["query"].toString();
    if (query.isEmpty() || query.size() > 512)
      return fail(QStringLiteral("PDF查询无效。"));
    result = QJsonDocument(
                 QJsonObject::fromVariantMap(exagent::searchPdfOnMainThread(
                     pdf, query, params["matchCase"].toBool())))
                 .toJson(QJsonDocument::Compact);
  } else
    return fail(QStringLiteral("PDF处理操作无效。"));
  if (!error.isEmpty() || result.isEmpty())
    return fail(error.isEmpty() ? QStringLiteral("PDF处理无结果。") : error);
  if (result.size() > 128 * 1024 * 1024 ||
      output.write(result) != result.size() || !output.flush())
    return fail(QStringLiteral("PDF处理结果无法写出。"));
  return 0;
}
