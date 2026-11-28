#pragma once
#include <QByteArray>
#include <QVariantMap>
#include <atomic>
#include <memory>
namespace exagent {
QByteArray exportPdfAnnotations(const QByteArray &, const QVariantList &,
                                QString *);
QVariantMap searchNativePdf(const QByteArray &, const QString &, bool,
                            const std::shared_ptr<std::atomic_bool> &);
// 仅原生辅助进程实现，宿主不得在渲染线程调用PDFKit。
QVariantMap searchPdfOnMainThread(const QByteArray &, const QString &, bool);
} // namespace exagent
