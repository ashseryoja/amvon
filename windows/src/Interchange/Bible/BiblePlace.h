#pragma once
#include "Bible.h"

namespace amvon {

/// A place in the text: one verse, or some that follow each other in a chapter. What is known of it in a translation is asked of `Bible`.
struct BiblePlace {
    QString book;
    int chapter = 1, from = 1, to = 1;
    bool holds(int verse) const { return from <= verse && verse <= to; }
    bool isSameChapter(const BiblePlace &o) const { return book == o.book && chapter == o.chapter; }
    /// “16–18”
    QString numbers() const { return from == to ? QString::number(from) : QString::number(from) + u'–' + QString::number(to); }
    Passage passage() const { return {book, {{{chapter, from}, {chapter, to}}}}; }
    bool operator==(const BiblePlace &) const = default;
};

/// Places gathered one by one.
namespace places {
/// All verses of `p` are among them.
bool has(const BiblePlace &p, const QList<BiblePlace> &list);
/// Adds a place or takes it out again. Verses next to each other make one place; taking one out of the middle leaves two.
QList<BiblePlace> toggled(const BiblePlace &p, const QList<BiblePlace> &list);
}

} // namespace amvon
