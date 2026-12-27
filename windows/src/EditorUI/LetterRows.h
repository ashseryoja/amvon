#pragma once
#include "PropertySheet.h"

namespace amvon::editor {

/// Everything about letters and paragraphs, for the text inspector and the quick text style.
void addLetterRows(const std::function<void(const QString &key, std::function<QVariant()>, std::function<void(const QVariant &)>)> &add, const StyleTarget &t);

} // namespace amvon::editor
