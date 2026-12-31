#pragma once
#include "Core/Json.h"
#include <QHash>
#include <climits>

namespace amvon {

struct BiblePlace;

/// One translation. Loaded from a file the user provides; Amvon comes without any.
struct Bible {
    struct Verse {
        int number = 0;
        QString text;
        /// The last number when several verses are translated together.
        std::optional<int> end;
        Verse() = default;
        Verse(int number, const QString &text, std::optional<int> end = {}) : number(number), text(text), end(end) {}
        int last() const { return end.value_or(number); }
        QString label() const { return end ? QString::number(number) + u'–' + QString::number(*end) : QString::number(number); }
        template<class V, class S> static void fields(V &v, S &s) { v("n", s.number); v("t", s.text); v("e", s.end); }
        bool operator==(const Verse &) const = default;
    };
    using Chapter = QList<Verse>;
    struct Book {
        QString code, name;
        QList<Chapter> chapters;
        /// Verses of a chapter, counted from 1.
        Chapter chapter(int n) const { return chapters.value(n - 1); }
        /// The next chapter after `n` that has verses, or with `d` −1 the one before; 0 when there is none.
        int chapterFrom(int n, int d) const;
        template<class V, class S> static void fields(V &v, S &s) { v("code", s.code); v("name", s.name); v("chapters", s.chapters); }
        bool operator==(const Book &) const = default;
    };
    QString name, abbreviation, language;
    QList<Book> books;
    template<class V, class S> static void fields(V &v, S &s) { v("name", s.name); v("abbreviation", s.abbreviation); v("language", s.language); v("books", s.books); }
    bool operator==(const Bible &) const = default;

    const Book *book(const QString &code) const { for (const auto &b : books) if (b.code == code) return &b; return nullptr; }
    int verseCount() const;
    /// The Greek and Slavonic tradition joins psalms 9 and 10, so most numbers after them are one lower.
    bool usesGreekPsalms() const;
    /// A few letters for the translation, or nothing if it has none.
    QString shortName() const { return abbreviation.isEmpty() ? (name.size() <= 12 ? name : QString()) : abbreviation; }

    struct Found;
    /// Verses of a passage, in order, each once.
    QList<Found> verses(const struct Passage &p) const;
    /// The name to print for a passage, in this translation's own words.
    QString title(const Passage &p) const;

    // Places of the page and the screen, see BiblePlace.h
    Chapter chapter(const BiblePlace &p) const;
    std::optional<Verse> verse(int n, const BiblePlace &p) const;
    /// Verses that are translated together are chosen together, and none that are not there.
    BiblePlace whole(BiblePlace p) const;
    /// The first verse of a book, if it has any.
    std::optional<BiblePlace> beginning(const QString &book) const;
    /// The verse after a place, or before it, over the end of a chapter too.
    std::optional<BiblePlace> neighbour(const BiblePlace &p, int d) const;
    /// The shortest or the longest verse of its chapter.
    BiblePlace extreme(bool longest, const BiblePlace &p) const;
    QString title(const BiblePlace &p) const;
};

struct VerseAddress {
    int chapter = 1, verse = 1;
    auto operator<=>(const VerseAddress &) const = default;
};
inline size_t qHash(const VerseAddress &a, size_t seed = 0) noexcept { return qHashMulti(seed, a.chapter, a.verse); }

/// Part of a book: “13:4–7,13”.
struct Passage {
    static constexpr int toEnd = INT_MAX;
    /// `verse` 0 at the start and `toEnd` at the end mean the whole chapter.
    struct Range {
        VerseAddress from, to;
        static Range chapter(int n) { return {{n, 0}, {n, toEnd}}; }
        bool isWhole() const { return from.verse <= 0 && to.verse == toEnd; }
        bool operator==(const Range &) const = default;
    };
    QString book;
    QList<Range> ranges;
    /// “13:4–7, 13”
    QString numbers() const;
    bool operator==(const Passage &) const = default;
};
struct Bible::Found { VerseAddress address; Verse verse; bool operator==(const Found &) const = default; };

/// Finds the same verses in a translation that numbers the psalms differently.
namespace psalms {
/// Address in `to` of a psalm verse of `from`.
VerseAddress map(const VerseAddress &a, const Bible &from, const Bible &to);
/// A psalm typed by its Russian name is meant as Russian Bibles number it, by its English or Armenian name as those do, whatever translation is open.
/// Nothing if this translation numbers psalms the same way, or its own name was typed.
std::optional<Passage> typed(const Passage &p, const QString &name, const Bible &b);
}

} // namespace amvon
