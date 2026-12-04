#include "snippet_context.h"
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
namespace exagent::lsp {
QHash<QString, QString> snippetContext(const QString &path, const QString &root,
                                     const QString &source, int cursor) {
  cursor = qBound(0, cursor, int(source.size()));
  const int start = cursor > 0 ? source.lastIndexOf('\n', cursor - 1) + 1 : 0;
  const int found = source.indexOf('\n', cursor);
  const int end = found < 0 ? int(source.size()) : found;
  int wordStart = cursor, wordEnd = cursor;
  auto word = [](QChar c) { return c.isLetterOrNumber() || c == '_'; };
  while (wordStart > 0 && word(source[wordStart - 1])) --wordStart;
  while (wordEnd < source.size() && word(source[wordEnd])) ++wordEnd;
  const QFileInfo file(path);
  const auto now = QDateTime::currentDateTime();
  const int line = QStringView(source).left(cursor).count('\n');
  return {{"TM_FILENAME", file.fileName()}, {"TM_FILENAME_BASE", file.completeBaseName()},
          {"TM_DIRECTORY", file.absolutePath()}, {"TM_FILEPATH", file.absoluteFilePath()},
          {"RELATIVE_FILEPATH", root.isEmpty() ? file.fileName() : QDir(root).relativeFilePath(path)},
          {"WORKSPACE_NAME", QFileInfo(root).fileName()}, {"WORKSPACE_FOLDER", root},
          {"TM_CURRENT_LINE", source.mid(start, end - start)},
          {"TM_CURRENT_WORD", source.mid(wordStart, wordEnd - wordStart)},
          {"TM_LINE_INDEX", QString::number(line)}, {"TM_LINE_NUMBER", QString::number(line + 1)},
          {"CURRENT_YEAR", now.toString("yyyy")}, {"CURRENT_YEAR_SHORT", now.toString("yy")},
          {"CURRENT_MONTH", now.toString("MM")}, {"CURRENT_DATE", now.toString("dd")},
          {"CURRENT_HOUR", now.toString("HH")}, {"CURRENT_MINUTE", now.toString("mm")},
          {"CURRENT_SECOND", now.toString("ss")}};
}
}
