#pragma once
#include "Core/Json.h"
#include <QStringList>

namespace amvon {

/// Kinds of song section that are recognised in pasted text, in English, Russian and Armenian.
enum class SectionKind { Verse, PreChorus, Chorus, Bridge, Intro, Interlude, Tag, Ending };
QString name(SectionKind k);

struct LyricOptions {
    enum class Pairing { Alphabet, Lines, Blocks, Separate };
    bool twoLanguages = false;
    Pairing pairing = Pairing::Alphabet;
    QString firstBox = QStringLiteral("Original"), secondBox = QStringLiteral("Armenian");
    /// 0 keeps the slides as divided by blank lines.
    int linesPerSlide = 0;
    bool recognisesGroups = true;
    template<class V, class S> static void fields(V &v, S &s)
    {
        v("twoLanguages", s.twoLanguages); v("pairing", s.pairing); v("firstBox", s.firstBox); v("secondBox", s.secondBox); v("linesPerSlide", s.linesPerSlide); v("recognisesGroups", s.recognisesGroups);
    }
    bool operator==(const LyricOptions &) const = default;
};
QString title(LyricOptions::Pairing p);
QString help(LyricOptions::Pairing p);

/// Song text divided into groups and slides, before any styling.
struct LyricDeck {
    struct Section {
        QString name;
        /// One text per box.
        QList<QStringList> slides;
        bool operator==(const Section &) const = default;
    };
    std::optional<QString> title;
    QStringList boxes;
    QList<Section> sections;
    /// Indexes of `sections` in singing order when the text repeats a group by its name alone.
    std::optional<QList<int>> order;
    int slideCount() const { int n = 0; for (const auto &s : sections) n += int(s.slides.size()); return n; }
    bool operator==(const LyricDeck &) const = default;
};

namespace lyrics {
struct Header { SectionKind kind = SectionKind::Verse; std::optional<int> number; QString rest; bool operator==(const Header &) const = default; };
enum class Script { Armenian, Cyrillic, Latin, Other };

LyricDeck parse(const QString &text, const QString &second = {}, const LyricOptions &o = {});
std::optional<Header> header(const QString &line, bool startsBlock = true);
/// The alphabet most letters of a text are from.
Script script(QStringView s);
}

} // namespace amvon

AMVON_NAMES(amvon::LyricOptions::Pairing, {LyricOptions::Pairing::Alphabet, "alphabet"}, {LyricOptions::Pairing::Lines, "lines"}, {LyricOptions::Pairing::Blocks, "blocks"}, {LyricOptions::Pairing::Separate, "separate"})
