#pragma once
#include "Bible.h"
#include <functional>
#include <memory>
#include <mutex>

namespace amvon {

/// Finds verses by words. All words must be in the verse, from their beginning; words in quotes must stand together. Works on any thread.
class BibleSearch {
public:
    struct Hit { QString book; VerseAddress address; QString text; bool operator==(const Hit &) const = default; };
    struct Result { QList<Hit> hits; int total = 0; };
    explicit BibleSearch(const Bible &b);
    ~BibleSearch();
    Result search(const QString &query, const QString &book = {}, int limit = 300, const std::function<bool()> &isCancelled = {}) const;

    /// The letter without its case and accents. 0: something between words; 1: a mark that belongs to a letter and is left out.
    static char16_t base(QChar c);
    /// Lower case, no accents, one spelling for Armenian, single spaces around every word.
    static QString fold(QStringView s);
    /// The words of a verse, marked where they are what was looked for.
    struct Word { QString word; bool found = false; bool operator==(const Word &) const = default; };
    static QList<Word> marks(const QString &text, const QString &query);
    struct Words;
private:
    struct Place { int book, chapter, verse; qsizetype start; };
    const Words &index() const;
    Hit hit(qsizetype p) const;
    Bible bible;
    QString text;
    QList<Place> places;
    bool hasArmenian = false;
    mutable std::once_flag once;
    mutable std::unique_ptr<Words> words;
};

} // namespace amvon
