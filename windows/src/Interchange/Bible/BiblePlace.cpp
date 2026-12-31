#include "BiblePlace.h"
#include <algorithm>

namespace amvon {

int Bible::Book::chapterFrom(int n, int d) const
{
    do n += d; while (n >= 1 && n <= chapters.size() && chapter(n).isEmpty());
    return n >= 1 && n <= chapters.size() ? n : 0;
}
Bible::Chapter Bible::chapter(const BiblePlace &p) const { const auto *b = book(p.book); return b ? b->chapter(p.chapter) : Chapter(); }
std::optional<Bible::Verse> Bible::verse(int n, const BiblePlace &p) const { for (const auto &v : chapter(p)) if (v.number <= n && v.last() >= n) return v; return {}; }
BiblePlace Bible::whole(BiblePlace p) const
{
    const auto all = chapter(p);
    if (all.isEmpty()) return p;
    const auto a = verse(p.from, p).value_or(all.first()), z = verse(p.to, p).value_or(all.last());
    p.from = a.number; p.to = qMax(a.number, z.last());
    return p;
}
std::optional<BiblePlace> Bible::beginning(const QString &code) const
{
    const auto *b = book(code);
    const int n = b ? b->chapterFrom(0, 1) : 0;
    return n ? std::optional(whole({code, n})) : std::nullopt;
}
std::optional<BiblePlace> Bible::neighbour(const BiblePlace &p, int d) const
{
    const auto all = chapter(p);
    if (d > 0) { for (const auto &v : all) if (v.number > p.to) return BiblePlace{p.book, p.chapter, v.number, v.last()}; }
    else for (auto v = all.crbegin(); v != all.crend(); ++v) if (v->last() < p.from) return BiblePlace{p.book, p.chapter, v->number, v->last()};
    const auto *b = book(p.book);
    const int n = b ? b->chapterFrom(p.chapter, d) : 0;
    if (!n) return {};
    const auto next = b->chapter(n);
    const auto &v = d > 0 ? next.first() : next.last();
    return BiblePlace{p.book, n, v.number, v.last()};
}
BiblePlace Bible::extreme(bool longest, const BiblePlace &p) const
{
    const auto all = chapter(p);
    if (all.isEmpty()) return p;
    const auto less = [](const Verse &a, const Verse &b) { return a.text.size() < b.text.size(); };
    const auto v = longest ? std::max_element(all.begin(), all.end(), less) : std::min_element(all.begin(), all.end(), less);
    return {p.book, p.chapter, v->number, v->last()};
}
QString Bible::title(const BiblePlace &p) const { return title(p.passage()); }

bool places::has(const BiblePlace &p, const QList<BiblePlace> &list)
{
    return std::any_of(list.begin(), list.end(), [&](const BiblePlace &x) { return x.isSameChapter(p) && x.holds(p.from) && x.holds(p.to); });
}
QList<BiblePlace> places::toggled(const BiblePlace &p, const QList<BiblePlace> &list)
{
    QList<BiblePlace> out;
    if (has(p, list)) {
        for (const auto &r : list) {
            if (!r.isSameChapter(p) || r.to < p.from || r.from > p.to) { out.append(r); continue; }
            if (r.from < p.from) out.append({r.book, r.chapter, r.from, p.from - 1});
            if (r.to > p.to) out.append({r.book, r.chapter, p.to + 1, r.to});
        }
        return out;
    }
    BiblePlace sum = p;
    qsizetype at = -1;
    for (const auto &r : list) {
        if (r.isSameChapter(p) && r.from <= p.to + 1 && r.to >= p.from - 1) { sum.from = qMin(sum.from, r.from); sum.to = qMax(sum.to, r.to); if (at < 0) at = out.size(); } else out.append(r);
    }
    out.insert(at < 0 ? out.size() : at, sum);
    return out;
}

} // namespace amvon
