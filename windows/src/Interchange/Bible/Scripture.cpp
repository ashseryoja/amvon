#include "Scripture.h"
#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace amvon {

QString title(ScriptureOptions::Reference r)
{
    switch (r) {
    case ScriptureOptions::Reference::After: return u"After the text"_s;
    case ScriptureOptions::Reference::Before: return u"Before the text"_s;
    case ScriptureOptions::Reference::Box: return u"In its own box"_s;
    case ScriptureOptions::Reference::None: return u"Off"_s;
    }
    return {};
}

namespace {
using Found = QList<Bible::Found>;
bool follows(const Bible::Found &a, const Bible::Found &b, const Bible::Book *book)
{
    if (a.address.chapter == b.address.chapter) return b.address.verse == a.verse.last() + 1;
    if (b.address.chapter != a.address.chapter + 1 || !book) return false;
    const auto c = book->chapter(a.address.chapter);
    return !c.isEmpty() && c.last().number == a.address.verse;
}
/// The same verses in the other translation.
Found twin(const Found &v, const QString &book, const Bible &a, const Bible &b)
{
    const auto *from = b.book(book);
    if (!from) return {};
    Found out;
    for (const auto &x : v) for (int n = x.verse.number; n <= x.verse.last(); ++n) {
        const VerseAddress at{x.address.chapter, n}, t = book == u"PSA" ? psalms::map(at, a, b) : at;
        for (const auto &w : from->chapter(t.chapter)) if (w.number <= t.verse && w.last() >= t.verse) { const Bible::Found f{{t.chapter, w.number}, w}; if (!out.contains(f)) out.append(f); break; }
    }
    return out;
}
QString join(const Found &v, const ScriptureOptions &o) { QStringList l; for (const auto &x : v) l.append(o.numbers ? x.verse.label() + u' ' + x.verse.text : x.verse.text); return l.join(o.newLines ? u'\n' : u' '); }
QString heading(const Found &v, const QString &book, const Bible &b, bool addsTranslation)
{
    if (v.isEmpty()) return {};
    const QString t = b.title({book, {Passage::Range{v.first().address, {v.last().address.chapter, v.last().verse.last()}}}});
    return addsTranslation && !b.shortName().isEmpty() ? t + u" ("_s + b.shortName() + u')' : t;
}
}

QStringList scripture::divide(const QString &s, int n)
{
    if (n <= 1) return {s};
    QStringList out;
    QStringView rest(s);
    for (int left = n; left > 1; --left) {
        const qsizetype target = rest.size() / left, reach = qMax<qsizetype>(12, target / 2);
        if (target <= 0) break;
        qsizetype best = -1, score = 0;
        QChar previous = u' ';
        for (qsizetype i = 0; i < rest.size() && i <= target + reach; ++i) {
            if ((rest[i] == u' ' || rest[i] == u'\n') && i >= target - reach && i > 0) {
                const qsizetype rank = QStringView(u".!?։:").contains(previous) ? 0 : QStringView(u";,—–՝»”").contains(previous) ? target / 5 : target / 2, x = qAbs(i - target) + rank;
                if (best < 0 || x < score) { best = i; score = x; }
            }
            previous = rest[i];
        }
        if (best < 0) break;
        out.append(rest.left(best).trimmed().toString());
        rest = rest.mid(best + 1);
    }
    out.append(rest.trimmed().toString());
    return out;
}
QList<ScriptureSlide> scripture::slides(const Passage &p, const Bible &first, const Bible *second, const ScriptureOptions &o, const Excess &excess)
{
    const Found found = first.verses(p);
    const auto *book = first.book(p.book);
    QList<ScriptureSlide> out;
    for (qsizetype i = 0; i < found.size();) {
        // A slide never jumps over verses that were not asked for.
        qsizetype j = i + 1;
        while (j < found.size() && j - i < qMax(1, o.versesPerSlide) && follows(found[j - 1], found[j], book)) ++j;
        const Found part = found.mid(i, j - i);
        i = j;
        QStringList boxes{join(part, o)}, titles{heading(part, p.book, first, o.addsTranslation)};
        if (second) { const Found other = twin(part, p.book, first, *second); boxes.append(join(other, o)); titles.append(heading(other, p.book, *second, o.addsTranslation)); }
        qsizetype longest = 0;
        for (const auto &b : boxes) longest = qMax(longest, b.size());
        int n = o.longest > 0 ? qMax(1, int((longest + o.longest - 1) / o.longest)) : 1;
        QList<QStringList> cut;
        auto count = [&] { qsizetype c = 0; for (const auto &x : cut) c = qMax(c, x.size()); return c; };
        auto at = [&](qsizetype k) { QStringList l; for (const auto &x : cut) l.append(x.value(k)); return l; };
        auto split = [&] { cut.clear(); for (const auto &b : boxes) cut.append(divide(b, n)); };
        split();
        if (excess) {
            auto worst = [&] { double w = 0; for (qsizetype k = 0; k < count(); ++k) w = qMax(w, excess(at(k))); return w; };
            double w = worst();
            for (int tries = 0; w > 1 && n < 30 && tries < 8; ++tries) { n = qMin(30, qMax(n + 1, int(std::ceil(n * w * 0.9)))); split(); w = worst(); }
        }
        for (qsizetype k = 0; k < count(); ++k) out.append({heading(part, p.book, first, false), at(k), titles});
    }
    return out;
}
ChapterSlides scripture::chapter(int n, const QString &book, int lower, int upper, const Bible &first, const Bible *second, const ScriptureOptions &o, const Excess &excess)
{
    const auto *b = first.book(book);
    const auto all = b ? b->chapter(n) : Bible::Chapter();
    if (all.isEmpty()) return {};
    const qsizetype per = qMax(1, o.versesPerSlide);
    qsizetype a = 0, z = all.size() - 1;
    while (a < all.size() && all[a].last() < lower) ++a;
    if (a == all.size()) a = 0;
    while (z >= 0 && all[z].number > upper) --z;
    z = qMax(a, z);
    using Range = std::pair<qsizetype, qsizetype>;
    QList<Range> ranges;
    auto pieces = [&](qsizetype from, qsizetype to) { for (qsizetype i = from; i < to; i += per) ranges.append({i, qMin(i + per, to)}); };
    pieces(0, a);
    if (z > a) { ranges.append({a, z + 1}); pieces(z + 1, all.size()); } else pieces(a, all.size());
    ChapterSlides out;
    for (const auto &[from, to] : ranges) {
        const int x = all[from].number, y = all[to - 1].last();
        ScriptureOptions one = o;
        one.versesPerSlide = int(to - from);
        const auto made = slides({book, {Passage::Range{{n, x}, {n, y}}}}, first, second, one, excess);
        for (int i = 0; i < made.size(); ++i) { out.slides.append(made[i]); out.places.append({x, qMax(x, y), i + 1, int(made.size())}); }
    }
    return out;
}
ProPresentation scripture::presentation(const QString &name, const QList<Part> &parts, const ScriptureOptions &o, const DeckBuilder &builder, const Passage *passage, const Bible *bible)
{
    DeckBuilder b = builder;
    b.fits = true;
    QList<DeckBuilder::Section> sections;
    for (const auto &p : parts) { DeckBuilder::Section s{p.title, {}}; for (const auto &x : p.slides) s.cues.append(cue(x, o, b)); sections.append(s); }
    ProPresentation out = b.presentation(name, sections);
    if (passage && bible && !passage->ranges.isEmpty()) {
        const auto &r = passage->ranges.first();
        auto range = [](int a, int z) { WireMessage m; m.setInt(1, a); m.setInt(2, z); return m; };
        const auto *book = bible->book(passage->book);
        const auto c = book ? book->chapter(r.to.chapter) : Bible::Chapter();
        const int last = c.isEmpty() ? 1 : c.last().last();
        WireMessage m;
        m.setString(2, book ? book->name : passage->book);
        m.setMessage(3, range(r.from.chapter, r.to.chapter));
        m.setMessage(4, range(qMax(1, r.from.verse), qMin(last, r.to.verse)));
        m.setString(5, bible->name);
        if (!bible->shortName().isEmpty()) m.setString(6, bible->shortName());
        out.raw.setMessage(15, m);
    }
    return out;
}
ProCue scripture::cue(const ScriptureSlide &s, const ScriptureOptions &o, const DeckBuilder &b)
{
    QStringList texts = s.texts;
    for (qsizetype i = 0; i < texts.size(); ++i) {
        const QString r = s.references.value(i);
        if (r.isEmpty() || texts[i].isEmpty()) continue;
        if (o.reference == ScriptureOptions::Reference::After) texts[i] += u'\n' + r;
        else if (o.reference == ScriptureOptions::Reference::Before) texts[i] = r + u'\n' + texts[i];
    }
    const QStringList names{o.firstBox, o.secondBox};
    QList<DeckBuilder::Named> named;
    for (qsizetype i = 0; i < qMin(texts.size(), names.size()); ++i) named.append({names[i], texts[i]});
    auto boxes = b.boxes(named);
    const double w = b.size.width, h = b.size.height;
    if (boxes.size() == 2 && o.sideBySide) for (int i = 0; i < 2; ++i) boxes[i].frame = ProRect{w * (0.05 + 0.46 * i), h * 0.083, w * 0.44, h * 0.834};
    if (o.reference == ScriptureOptions::Reference::Box) {
        for (auto &x : boxes) { x.frame.y *= 0.93; x.frame.height *= 0.9; }
        QStringList r;
        for (const auto &x : s.references) if (!x.isEmpty() && !r.contains(x)) r.append(x);
        boxes.append({theming::reference, r.join(u" · "_s), ProRect{w * 0.0625, h * 0.87, w * 0.875, h * 0.09}, 48 * h / 1080});
    }
    return b.cue(boxes, s.title);
}

} // namespace amvon
