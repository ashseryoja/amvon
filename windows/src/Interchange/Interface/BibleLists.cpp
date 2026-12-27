#include "BibleLists.h"

using namespace Qt::StringLiterals;

namespace amvon {

void VerseList::show(const VerseSpot &c, const Bible::Chapter &v, const State &s)
{
    if (!c.isSameChapter(chapter) || v != verses) {
        const auto before = verses.size();
        beginResetModel();
        chapter = c; verses = v; state = s;
        endResetModel();
        if (before != verses.size()) emit countChanged();
        emit replaced();
        return;
    }
    if (s == state) return;
    const State old = std::exchange(state, s);
    for (int i = 0; i < count(); ++i) {
        QList<int> roles;
        for (const int r : {int(Chosen), int(Live), int(Part), int(Picked)}) if (value(verses[i], r, old) != value(verses[i], r, state)) roles.append(r);
        if (!roles.isEmpty()) emit dataChanged(index(i), index(i), roles);
    }
}
QVariant VerseList::value(const Bible::Verse &v, int role, const State &s) const
{
    const bool live = s.live && s.live->isSameChapter(chapter) && s.live->holds(v.number);
    switch (role) {
    case Number: return v.number;
    case Label: return v.label();
    case Words: return v.text;
    case Chosen: return s.chosen && s.chosen->holds(v.number);
    case Live: return live;
    case Part: return live ? s.part : QString();
    case Picked: return s.picked && spots::has({chapter.book, chapter.chapter, v.number, v.number}, *s.picked);
    default: return {};
    }
}
QVariant VerseList::data(const QModelIndex &i, int role) const { return i.row() >= 0 && i.row() < count() ? value(verses[i.row()], role, state) : QVariant(); }
QHash<int, QByteArray> VerseList::roleNames() const { return {{Number, "number"}, {Label, "label"}, {Words, "words"}, {Chosen, "chosen"}, {Live, "live"}, {Part, "part"}, {Picked, "picked"}}; }
int VerseList::row(int verse) const { for (int i = count() - 1; i >= 0; --i) if (verses[i].number <= verse) return i; return -1; }

void HitList::show(const QList<BibleSearch::Hit> &h, const QString &q, const Bible *b, const State &s)
{
    if (h != hits || q != query) {
        const bool isNew = h != hits;
        const auto before = hits.size();
        beginResetModel();
        hits = h; query = q; state = s; titles.clear();
        for (const auto &x : h) { const auto *k = b ? b->book(x.book) : nullptr; titles.append((k ? k->name : x.book) + u' ' + QString::number(x.address.chapter) + u':' + QString::number(x.address.verse)); }
        endResetModel();
        if (before != hits.size()) emit countChanged();
        if (isNew) emit replaced();
        return;
    }
    if (s == state) return;
    const State old = std::exchange(state, s);
    for (int i = 0; i < count(); ++i) {
        QList<int> roles;
        for (const int r : {int(Chosen), int(Live), int(Picked)}) if (value(i, r, old) != value(i, r, state)) roles.append(r);
        if (!roles.isEmpty()) emit dataChanged(index(i), index(i), roles);
    }
}
QVariant HitList::value(int row, int role, const State &s) const
{
    const auto &h = hits[row];
    switch (role) {
    case Title: return titles.value(row);
    case Words: {
        // \x01 and \x02 stand around what was found; the page gives them its colour.
        QString out;
        for (const auto &m : BibleSearch::marks(h.text, query)) { if (!out.isEmpty()) out += u' '; const QString w = m.word.toHtmlEscaped(); out += m.found ? u'\x01' + w + u'\x02' : w; }
        return out;
    }
    case Chosen: return row == s.chosen;
    case Live: return s.live && s.live->book == h.book && s.live->chapter == h.address.chapter && s.live->holds(h.address.verse);
    case Picked: return s.picked && spots::has({h.book, h.address.chapter, h.address.verse, h.address.verse}, *s.picked);
    default: return {};
    }
}
QVariant HitList::data(const QModelIndex &i, int role) const { return i.row() >= 0 && i.row() < count() ? value(i.row(), role, state) : QVariant(); }
QHash<int, QByteArray> HitList::roleNames() const { return {{Title, "title"}, {Words, "words"}, {Chosen, "chosen"}, {Live, "live"}, {Picked, "picked"}}; }

bool spots::has(const VerseSpot &s, const QList<VerseSpot> &list)
{
    for (const auto &x : list) if (x.isSameChapter(s) && x.holds(s.from) && x.holds(s.to)) return true;
    return false;
}
QList<VerseSpot> spots::toggled(const VerseSpot &s, const QList<VerseSpot> &list)
{
    QList<VerseSpot> out;
    if (has(s, list)) {
        for (const auto &r : list) {
            if (!r.isSameChapter(s) || r.to < s.from || r.from > s.to) { out.append(r); continue; }
            if (r.from < s.from) out.append({r.book, r.chapter, r.from, s.from - 1});
            if (r.to > s.to) out.append({r.book, r.chapter, s.to + 1, r.to});
        }
        return out;
    }
    VerseSpot sum = s;
    qsizetype at = -1;
    for (const auto &r : list) {
        if (r.isSameChapter(s) && r.from <= s.to + 1 && r.to >= s.from - 1) { sum.from = qMin(sum.from, r.from); sum.to = qMax(sum.to, r.to); if (at < 0) at = out.size(); } else out.append(r);
    }
    out.insert(at < 0 ? out.size() : at, sum);
    return out;
}

} // namespace amvon
