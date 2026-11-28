#include "pdf_native.h"
#import <AppKit/AppKit.h>
#import <PDFKit/PDFKit.h>
#include <QJsonObject>
#include <QVariantList>
namespace exagent {
QByteArray exportPdfAnnotations(const QByteArray &bytes,
                                const QVariantList &notes, QString *error) {
  // 仅由独立辅助程序主线程调用，PDFKit对象不跨线程共享或析构。
  @autoreleasepool {
    NSData *data = [NSData dataWithBytes:bytes.constData() length:bytes.size()];
    PDFDocument *document = [[PDFDocument alloc] initWithData:data];
    if (!document || document.isLocked) {
      *error = QStringLiteral("PDF无法读取或已加密。");
      return {};
    }
    for (const auto &value : notes) {
      const auto note = value.toMap();
      const int index = note.value("page").toInt();
      if (index < 0 || NSUInteger(index) >= document.pageCount) {
        *error = QStringLiteral("批注页码无效。");
        return {};
      }
      PDFPage *page = [document pageAtIndex:index];
      const auto crop = [page boundsForBox:kPDFDisplayBoxCropBox];
      const int rotation = ((int(page.rotation) % 360) + 360) % 360;
      const double x = note.value("x").toDouble(),
                   y = note.value("y").toDouble(),
                   w = note.value("width").toDouble(),
                   h = note.value("height").toDouble();
      auto point = [&](double u, double v) {
        switch (rotation) {
        case 90:
          return NSMakePoint(crop.origin.x + v * crop.size.width,
                             crop.origin.y + u * crop.size.height);
        case 180:
          return NSMakePoint(crop.origin.x + (1 - u) * crop.size.width,
                             crop.origin.y + v * crop.size.height);
        case 270:
          return NSMakePoint(crop.origin.x + (1 - v) * crop.size.width,
                             crop.origin.y + (1 - u) * crop.size.height);
        default:
          return NSMakePoint(crop.origin.x + u * crop.size.width,
                             crop.origin.y + (1 - v) * crop.size.height);
        }
      };
      const auto a = point(x, y), b = point(x + w, y + h);
      const auto bounds = NSMakeRect(qMin(a.x, b.x), qMin(a.y, b.y),
                                     qAbs(b.x - a.x), qAbs(b.y - a.y));
      const bool region = note.value("kind").toInt() == 1;
      PDFAnnotation *annotation = [[PDFAnnotation alloc]
          initWithBounds:bounds
                 forType:region ? PDFAnnotationSubtypeSquare
                                : PDFAnnotationSubtypeText
          withProperties:nil];
      annotation.contents = [NSString stringWithUTF8String:note.value("text")
                                                               .toString()
                                                               .toUtf8()
                                                               .constData()];
      annotation.color = region ? [NSColor colorWithRed:.95
                                                  green:.70
                                                   blue:.08
                                                  alpha:.6]
                                : [NSColor systemBlueColor];
      if (region) {
        annotation.interiorColor = [NSColor colorWithRed:1
                                                   green:.8
                                                    blue:.1
                                                   alpha:.25];
        PDFBorder *border = [[PDFBorder alloc] init];
        border.lineWidth = 0;
        annotation.border = border;
      }
      [page addAnnotation:annotation];
    }
    NSData *result = document.dataRepresentation;
    if (!result) {
      *error = QStringLiteral("PDF批注编码失败。");
      return {};
    }
    return QByteArray(static_cast<const char *>(result.bytes), result.length);
  }
}
QVariantMap searchPdfOnMainThread(const QByteArray &bytes, const QString &query,
                                  bool matchCase) {
  @autoreleasepool {
    PDFDocument *document = [[PDFDocument alloc]
        initWithData:[NSData dataWithBytes:bytes.constData()
                                    length:bytes.size()]];
    if (!document || document.isLocked || document.pageCount > 2000)
      return {{"error", QStringLiteral("PDF无法读取、已加密或页数超过限制。")}};
    NSString *needle = [[NSString alloc]
        initWithCharacters:reinterpret_cast<const unichar *>(query.utf16())
                    length:query.size()];
    QVariantList results;
    qsizetype scanned = 0;
    bool truncated = false;
    int pages = 0;
    for (NSUInteger p = 0; p < document.pageCount; p++) {
      PDFPage *page = [document pageAtIndex:p];
      NSString *text = page.string ?: @"";
      NSUInteger length = MIN(text.length, NSUInteger(1024 * 1024));
      if (text.length > length)
        truncated = true;
      scanned += length;
      if (scanned > 32 * 1024 * 1024) {
        truncated = true;
        break;
      }
      pages++;
      const auto crop = [page boundsForBox:kPDFDisplayBoxCropBox];
      const auto rotation = ((int(page.rotation) % 360) + 360) % 360;
      const double width = rotation == 90 || rotation == 270 ? crop.size.height
                                                             : crop.size.width,
                   height = rotation == 90 || rotation == 270
                                ? crop.size.width
                                : crop.size.height;
      const auto transform = CGPDFPageGetDrawingTransform(
          page.pageRef, kCGPDFCropBox, CGRectMake(0, 0, width, height), 0,
          true);
      NSUInteger at = 0;
      while (at < length) {
        const auto range =
            [text rangeOfString:needle
                        options:matchCase ? 0 : NSCaseInsensitiveSearch
                          range:NSMakeRange(at, length - at)];
        if (range.location == NSNotFound)
          break;
        PDFSelection *selection = [page selectionForRange:range];
        const auto rect = CGRectApplyAffineTransform(
            [selection boundsForPage:page], transform);
        QVariantList bounds;
        if (width > 0 && height > 0 && !CGRectIsEmpty(rect) &&
            !CGRectIsInfinite(rect) && !CGRectIsNull(rect))
          bounds.append(
              QVariantMap{{"x", rect.origin.x / width},
                          {"y", (height - CGRectGetMaxY(rect)) / height},
                          {"width", rect.size.width / width},
                          {"height", rect.size.height / height}});
        const NSUInteger start = range.location > 35 ? range.location - 35 : 0;
        NSString *snippet = [text
            substringWithRange:NSMakeRange(start, MIN(length - start,
                                                      range.length + 70))];
        results.append(QVariantMap{
            {"page", int(p)},
            {"index", int(range.location)},
            {"text", QString::fromUtf8(snippet.UTF8String).replace('\n', ' ')},
            {"bounds", bounds}});
        at = range.location + MAX(NSUInteger(1), range.length);
        if (results.size() >= 1000) {
          truncated = true;
          break;
        }
      }
      if (results.size() >= 1000)
        break;
    }
    return {{"results", results}, {"truncated", truncated}, {"pages", pages}};
  }
}
} // namespace exagent
