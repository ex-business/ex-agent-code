#include "snippet.h"
#include <algorithm>
namespace exagent::lsp {
Snippet snippet(const QString &source, const QHash<QString, QString> &variables) {
  Snippet result;
  if (source.size() > 65536) { result.error = QStringLiteral("补全模板过长。"); return result; }
  auto fail = [&](const QString &why) { result.error = why; return result; };
  int i = 0;
  // 默认值不递归解释，拒绝嵌套或命令语法；反斜杠只消费规范允许转义的字符。
  auto literal = [&](QString *out) {
    while (i < source.size()) {
      auto ch = source[i++];
      if (ch == '}') return true;
      if (ch == '\\' && i < source.size() && QStringLiteral("$\\}").contains(source[i])) ch = source[i++];
      else if (ch == '$' || ch == '{') return false;
      *out += ch;
    }
    return false;
  };
  while (i < source.size()) {
    if (result.text.size() >= 65536) return fail(QStringLiteral("展开后的补全模板过长。"));
    auto ch = source[i++];
    if (ch == '\\' && i < source.size() && QStringLiteral("$\\}").contains(source[i])) {
      result.text += source[i++]; continue;
    }
    if (ch != '$') { result.text += ch; continue; }
    const bool braces = i < source.size() && source[i] == '{';
    if (braces) ++i;
    const int begin = i;
    const bool number = i < source.size() && source[i] >= '0' && source[i] <= '9';
    if (number) while (i < source.size() && source[i] >= '0' && source[i] <= '9') ++i;
    else if (i < source.size() && (source[i].isLetter() || source[i] == '_'))
      while (i < source.size() && (source[i].isLetterOrNumber() || source[i] == '_')) ++i;
    if (i == begin) return fail(QStringLiteral("补全模板中的变量或占位符无效。"));
    const auto key = source.mid(begin, i - begin);
    bool valid = false;
    const int index = number ? key.toInt(&valid) : -1;
    if (number && (!valid || index > 1000)) return fail(QStringLiteral("补全占位符编号无效。"));
    QString value;
    QStringList choices;
    bool hasDefault = false;
    if (braces) {
      if (i < source.size() && source[i] == ':') {
        ++i; hasDefault = true;
        if (!literal(&value)) return fail(QStringLiteral("补全默认值未闭合或包含暂不支持的嵌套语法。"));
      } else if (number && i < source.size() && source[i] == '|') {
        ++i; bool closed = false; QString option;
        while (i < source.size()) {
          auto c = source[i++];
          if (c == '\\' && i < source.size() && QStringLiteral(",|\\").contains(source[i])) option += source[i++];
          else if (c == ',') { choices.append(option); option.clear(); }
          else if (c == '|' && i < source.size() && source[i] == '}') {
            ++i; choices.append(option); closed = true; break;
          } else option += c;
          if (choices.size() >= 100) return fail(QStringLiteral("补全选项超过100项。"));
        }
        if (!closed) return fail(QStringLiteral("补全选项未闭合。"));
        value = choices.first();
      } else if (i < source.size() && source[i] == '}') ++i;
      else return fail(QStringLiteral("此补全模板包含暂不支持的变换或语法。"));
    }
    if (!number) {
      if (variables.contains(key)) {
        if (!variables[key].isEmpty() || !hasDefault) value = variables[key];
      } else if (!hasDefault) return fail(QStringLiteral("此补全变量没有可用上下文：") + key);
    } else {
      for (const auto &stop : result.stops)
        if (stop.index == index) return fail(QStringLiteral("此补全模板包含镜像占位符，未插入。"));
      result.stops.append({index, int(result.text.size()), int(result.text.size() + value.size()), choices});
    }
    if (result.text.size() + value.size() > 65536) return fail(QStringLiteral("展开后的补全模板过长。"));
    result.text += value;
  }
  std::stable_sort(result.stops.begin(), result.stops.end(), [](const auto &a, const auto &b) {
    return (a.index == 0 ? 1001 : a.index) < (b.index == 0 ? 1001 : b.index);
  });
  return result;
}
}
