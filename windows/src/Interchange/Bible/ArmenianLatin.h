#pragma once
#include <QByteArray>
#include <QList>
#include <QStringView>
#include <optional>
#include <span>

namespace amvon {

/// Armenian typed with Latin letters. Everybody does it a little differently: “Saxmos” and “Saghmos” are the same word.
/// Nothing is translated into Armenian. A typed word is compared with an Armenian one letter by letter, each of which may be written in several ways.
namespace latin {
/// How much of an Armenian word was typed. `Opens`: up to the middle of a letter that takes two, “sag” of “saghmos”.
enum class Fit { None, Opens, Begins, Whole };
/// Letters of an Armenian word in the spelling of `armenian::fold` as small numbers; others keep apart from them.
QList<quint16> letters(QStringView armenian);
/// What was typed, in lower case and without accents. Nothing if it is not Latin.
std::optional<QByteArray> typed(QStringView s);
Fit fit(const QByteArray &typed, std::span<const quint16> word, bool rare = false);
inline Fit fit(const QByteArray &t, QStringView word, bool rare = false) { const auto l = letters(word); return fit(t, std::span<const quint16>(l.constData(), size_t(l.size())), rare); }
}

} // namespace amvon
