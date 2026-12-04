#include "completion_edit.h"
#include "text_edits.h"
namespace exagent::lsp {
QJsonObject completionDefaults(QJsonObject item, const QJsonObject &defaults) {
  if (!item.contains("insertTextFormat") && defaults.contains("insertTextFormat"))
    item["insertTextFormat"] = defaults["insertTextFormat"];
  if (!item.contains("textEdit") && defaults["editRange"].isObject()) {
    const auto range = defaults["editRange"].toObject();
    QJsonObject edit;
    if (range.contains("insert") || range.contains("replace")) edit = range;
    else edit["range"] = range;
    edit["newText"] = item.value("textEditText").toString(item["label"].toString());
    item["textEdit"] = edit;
  }
  return item;
}
QJsonObject completionEdit(const QString &source, const QJsonObject &item,
                          int cursor, int wordStart, QString *error) {
  auto edit = item["textEdit"].toObject();
  if (edit.contains("insert") || edit.contains("replace")) {
    const auto insert = edit["insert"].toObject(), replace = edit["replace"].toObject();
    const auto from = insert["start"].toObject(), to = insert["end"].toObject();
    const int start = offset(source, from), insertEnd = offset(source, to),
              replaceStart = offset(source, replace["start"].toObject()),
              end = offset(source, replace["end"].toObject());
    if (start < 0 || start != replaceStart || insertEnd < cursor || cursor < start ||
        end < insertEnd || from["line"] != to["line"] ||
        from["line"] != replace["end"].toObject()["line"] || !edit["newText"].isString()) {
      *error = QStringLiteral("语言服务返回的插入/替换补全范围无效，未修改正文。");
      return {};
    }
    return {{"range", replace}, {"newText", edit["newText"]}};
  }
  if (!edit.isEmpty()) return edit;
  return {{"range", QJsonObject{{"start", position(source, wordStart)},
                                {"end", position(source, cursor)}}},
          {"newText", item.value("insertText").toString(item["label"].toString())}};
}
}
