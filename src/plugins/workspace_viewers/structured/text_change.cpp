#include "text_change.h"
#include "plugins/workspace_editor/editor_document.h"
namespace exagent {
bool applyStructuredText(EditorDocument *document, const QString &before,
                         const QString &after) {
  if (!document || !document->editable() || before == after)
    return before == after;
  int prefix = 0, suffix = 0;
  while (prefix < before.size() && prefix < after.size() &&
         before[prefix] == after[prefix])
    ++prefix;
  if (prefix > 0 && prefix < before.size() && before[prefix].isLowSurrogate())
    --prefix;
  while (suffix < before.size() - prefix && suffix < after.size() - prefix &&
         before[before.size() - suffix - 1] == after[after.size() - suffix - 1])
    ++suffix;
  if (suffix > 0 && before[before.size() - suffix].isLowSurrogate())
    --suffix;
  return document->applyTextEdits(
      before, {{prefix, int(before.size()) - suffix,
                after.mid(prefix, after.size() - prefix - suffix)}});
}
} // namespace exagent
