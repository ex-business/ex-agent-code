#include "pdf_native.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
namespace exagent {
namespace {
QByteArray request(int operation, const QByteArray &pdf, QJsonObject parameters,
                   QString *error,
                   const std::shared_ptr<std::atomic_bool> &cancel = {}) {
  const auto program =
      QCoreApplication::applicationDirPath() + "/ex-pdf-worker";
  if (!QFileInfo(program).isExecutable()) {
    *error = QStringLiteral("PDF原生辅助程序不可用，请检查应用安装包。");
    return {};
  }
  QProcess process;
  process.setProgram(program);
  process.start();
  if (!process.waitForStarted(5000)) {
    *error = QStringLiteral("PDF原生辅助程序启动失败。");
    return {};
  }
  parameters["operation"] = operation;
  process.write(QJsonDocument(parameters).toJson(QJsonDocument::Compact) +
                '\n');
  process.write(pdf);
  process.closeWriteChannel();
  QElapsedTimer timer;
  timer.start();
  QByteArray output, details;
  // 后台等待受超时、输出预算和取消约束；不阻塞界面线程，不持有共享PDFKit对象。
  while (process.state() != QProcess::NotRunning) {
    process.waitForFinished(100);
    output += process.readAllStandardOutput();
    details += process.readAllStandardError();
    if (output.size() > 128 * 1024 * 1024 || details.size() > 65536 ||
        timer.elapsed() > 120000 || (cancel && cancel->load())) {
      process.kill();
      process.waitForFinished(1000);
      *error = QStringLiteral("PDF处理已取消、超时或超过容量限制。");
      return {};
    }
  }
  output += process.readAllStandardOutput();
  details += process.readAllStandardError();
  if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0 ||
      output.size() > 128 * 1024 * 1024) {
    *error = QStringLiteral("PDF原生处理失败：") +
             QString::fromUtf8(details.left(1200));
    return {};
  }
  return output;
}
} // namespace
QByteArray exportPdfAnnotations(const QByteArray &pdf,
                                const QVariantList &notes, QString *error) {
  return request(1, pdf, {{"annotations", QJsonArray::fromVariantList(notes)}},
                 error);
}
QVariantMap searchNativePdf(const QByteArray &pdf, const QString &query,
                            bool matchCase,
                            const std::shared_ptr<std::atomic_bool> &cancel) {
  QString error;
  const auto data = request(
      2, pdf, {{"query", query}, {"matchCase", matchCase}}, &error, cancel);
  if (!error.isEmpty())
    return {{"error", error}};
  QJsonParseError parse;
  const auto result = QJsonDocument::fromJson(data, &parse);
  if (parse.error != QJsonParseError::NoError || !result.isObject())
    return {{"error", QStringLiteral("PDF原生搜索响应无效。")}};
  return result.object().toVariantMap();
}
} // namespace exagent
