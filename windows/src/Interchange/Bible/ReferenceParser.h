#pragma once
#include "BibleBooks.h"

namespace amvon {

/// Understands references as people write them: “John 3:16-18”, “Ин. 3:16–18”, “1 Кор 13:4-7,13; 14:1”, “Псалом 22”, “Jude 3”.
namespace references {
struct Result {
    QList<Passage> passages;
    /// The names of the books as they were typed, one for each passage.
    QStringList names;
    /// Books a beginning could mean, to offer them while typing.
    QStringList suggestions;
};
/// Books of one chapter: “Jude 3” is a verse.
bool isSingle(const QString &code);
/// `names` are the book names of the open translation, which may be in any language.
Result parse(const QString &text, const QList<BibleBook::Name> &names = {});
/// “13:4-7,13” · “3:16-4:2” · “3-4” · “22”. Nothing if it makes no sense.
std::optional<QList<Passage::Range>> numbers(const QString &s, bool single);
}

} // namespace amvon
