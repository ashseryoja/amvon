#pragma once
#include <QStringList>

namespace amvon {

/// Writes the old and the new Armenian spelling one way, so that a word typed in either finds the other: Աստուած = Աստված, մօտ = մոտ, լոյս = լույս.
/// The result is only for comparing, never for showing.
namespace armenian {
/// Letters, not the marks between them.
inline bool isLetter(QChar u) { const auto v = u.unicode(); return (v >= 0x531 && v <= 0x556) || (v >= 0x561 && v <= 0x588); }
/// One word in lower case, without punctuation.
QString fold(QStringView word);
/// What the beginning of a word may look like once the rest is typed: “աստու” goes on as “աստված”.
QStringList beginnings(const QString &word);
}

} // namespace amvon
