#include "SlideRenderer.h"
#include <QSet>
#include <QTextBoundaryFinder>
#include <algorithm>

// Sources/Render/Text.swift, `Theming`, rule by rule.

namespace amvon::theming {

static double prominence(const ProElement &e, const ProSize &canvas)
{
    const auto f = e.frame();
    return qMax(0.0, qMin(f.x + f.width, canvas.width) - qMax(f.x, 0.0)) * qMax(0.0, qMin(f.y + f.height, canvas.height) - qMax(f.y, 0.0));
}
static bool isBare(const ProElement &e) { return (e.raw.integer(4).value_or(0) & 3) == 1 && !isTextBox(e); }
static QList<int> texts(const QList<ProElement> &l) { QList<int> o; for (int i = 0; i < l.size(); ++i) if (isTextBox(l[i])) o.append(i); return o; }

ProSlide apply(const std::optional<ProSlide> &theme, const ProSlide &slide)
{
    if (!theme) return slide;
    const auto look = theme->elements();
    QList<ProElement> spots, source;
    for (const auto &e : look) if (isTextBox(e)) spots.append(e);
    // Shapes that came with an earlier theme give way to this one.
    for (const auto &e : slide.elements()) if (!isBare(e)) source.append(e);
    QHash<int, ProElement> match;
    // 1. Same name, in any order.
    for (int i = 0; i < source.size(); ++i) if (isTextBox(source[i]) && !source[i].name().isEmpty())
        for (int j = 0; j < spots.size(); ++j) if (spots[j].name().compare(source[i].name(), Qt::CaseInsensitive) == 0) { match.insert(i, spots.takeAt(j)); break; }
    // 2. Others take the remaining places, most prominent first.
    std::stable_sort(spots.begin(), spots.end(), [&](const ProElement &a, const ProElement &b) { return prominence(a, theme->size()) > prominence(b, theme->size()); });
    for (int i = 0; i < source.size() && !spots.isEmpty(); ++i) if (isTextBox(source[i]) && !match.contains(i)) match.insert(i, spots.takeFirst());
    ProSlide out = slide;
    out.setSize(theme->size());
    const double kx = theme->size().width / qMax(slide.size().width, 1.0), ky = theme->size().height / qMax(slide.size().height, 1.0);
    // Theme shapes come first, so they sit behind the words.
    QList<ProElement> list;
    for (const auto &e : look) if (!isTextBox(e)) list.append(e);
    for (int i = 0; i < source.size(); ++i) {
        // The object itself stays: identity, live text, visibility and anything unfamiliar belong to the slide.
        ProElement r = source[i];
        if (const auto t = match.constFind(i); t != match.constEnd()) adoptStyle(r, *t);
        else { const auto f = r.frame(); r.setFrame(ProRect(f.x * kx, f.y * ky, f.width * kx, f.height * ky)); } // 3. No place left: keeps its own look and position.
        list.append(r);
    }
    out.setElements(list);
    const auto first = buildOrder(*theme), own = buildOrder(slide);
    if (!first.isEmpty() || !own.isEmpty()) {
        QSet<QString> live;
        for (const auto &e : list) { if (const auto b = buildIn(e)) live.insert(b->id); if (const auto b = buildOut(e)) live.insert(b->id); }
        QStringList order;
        for (const auto &id : first) if (live.contains(id)) order.append(id);
        const auto taken = order;
        for (const auto &id : own) if (live.contains(id) && !taken.contains(id)) order.append(id);
        setBuildOrder(out, order);
    }
    return out;
}

static QList<ProRect> parts(const ProRect &f, const QList<int> &letters, bool across)
{
    if (letters.size() <= 1) return {f};
    const double gap = qMin(f.width, f.height) * 0.04, w = (f.width - gap) / 2;
    double sum = 0, all = 0, y = f.y;
    for (const int n : letters) sum += qMax(1, n);
    QList<double> share;
    for (const int n : letters) { share.append(qMax(0.14, qMax(1, n) / sum)); all += share.last(); }
    QList<ProRect> out;
    for (int k = 0; k < share.size(); ++k) {
        const double h = (f.height - gap * double(letters.size() - 1)) * share[k] / all;
        out.append(across ? ProRect(f.x + k * (w + gap), f.y, w, f.height) : ProRect(f.x, y, f.width, h));
        y += h + gap;
    }
    return out;
}
/// Several texts in one place: side by side, or one above the other with more room for the longer one.
static void share(const ProElement &best, const QList<int> &which, bool across, QList<ProElement> &list)
{
    QList<int> letters;
    for (const int i : which) { const auto s = RichText::plain(list[i]); int n = 0; QTextBoundaryFinder f(QTextBoundaryFinder::Grapheme, s); while (f.toNextBoundary() > 0) ++n; letters.append(n); }
    const auto places = parts(best.frame(), letters, across);
    for (int i = 0; i < qMin(which.size(), places.size()); ++i) { adoptStyle(list[which[i]], best); list[which[i]].setFrame(places[i]); }
}
static void shrink(const QList<int> &which, QList<ProElement> &list)
{
    using S = ProElement::Scaling;
    for (const int i : which) {
        list[i].setSmallestText(std::nullopt);
        if (const auto s = list[i].textScaling(); s != S::FontBoth) list[i].setTextScaling(s == S::FontUp ? S::FontBoth : S::FontDown);
    }
}
/// Two texts that stood side by side stay so.
static bool isAcross(const QList<int> &which, const QList<ProElement> &list, const ProSlide &slide)
{
    QList<ProRect> own;
    const auto was = slide.elements();
    for (const int i : which) for (const auto &e : was) if (e.id() == list[i].id()) { own.append(e.frame()); break; }
    return own.size() == 2 && own[0].x + own[0].width <= own[1].x;
}
ProSlide fit(const std::optional<ProSlide> &theme, const ProSlide &slide)
{
    if (!theme) return slide;
    const auto canvas = theme->size();
    QList<ProElement> kept, seen;
    for (const auto &e : theme->elements()) {
        const bool isSeen = isTextBox(e) && !e.isHidden() && prominence(e, canvas) > e.frame().width * e.frame().height / 2;
        if (isSeen) seen.append(e);
        if (isSeen || !isTextBox(e)) kept.append(e);
    }
    if (seen.isEmpty()) return apply(theme, slide);
    auto look = *theme;
    look.setElements(kept);
    auto out = apply(look, slide);
    auto list = out.elements();
    const auto all = texts(list);
    if (all.size() > seen.size()) {
        const auto best = std::max_element(seen.constBegin(), seen.constEnd(), [&](const ProElement &a, const ProElement &b) { return prominence(a, canvas) < prominence(b, canvas); });
        share(*best, all, isAcross(all, list, slide), list);
    }
    shrink(all, list);
    out.setElements(list);
    return out;
}

static std::optional<ProElement> box(const ProSlide &look, const QString &name) { for (const auto &e : look.elements()) if (isTextBox(e) && e.name() == name) return e; return std::nullopt; }
std::function<double(const QStringList &)> excess(const ProSlide &look, bool across)
{
    const auto v = box(look, verse);
    const auto least = v ? TextFit(*v).least() : std::nullopt;
    if (!least) return {};
    const auto base = RichText::baseStyle(*v);
    const auto style = RichText(QStringLiteral(" "), base).scaled(*least / base.character.size).styleAt(0);
    return [v = *v, m = margins(*v), style, across](const QStringList &all) {
        QStringList own;
        QList<int> letters;
        for (const auto &s : all) if (!s.isEmpty()) { own.append(s); int n = 0; QTextBoundaryFinder f(QTextBoundaryFinder::Grapheme, s); while (f.toNextBoundary() > 0) ++n; letters.append(n); }
        const auto places = parts(v.frame(), letters, across && own.size() == 2);
        double worst = 0;
        for (int i = 0; i < own.size(); ++i) {
            const RichText words(own[i], style);
            worst = qMax(worst, TextLayout::height_(RichText::display(v, &words), qMax(1.0, places[i].width - m.left - m.right)) / qMax(1.0, places[i].height - m.top - m.bottom));
        }
        return worst;
    };
}
ProSlide scripture(const ProSlide &look, const ProSlide &slide)
{
    const auto v = box(look, verse);
    if (!v) return fit(look, slide);
    ProSlide out = slide;
    out.setSize(look.size()); out.setBackground(look.background()); out.setDrawsBackground(look.drawsBackground());
    QList<ProElement> list;
    for (const auto &e : look.elements()) if (!isTextBox(e)) list.append(e);
    for (const auto &e : slide.elements()) if (!isBare(e)) list.append(e);
    const auto place = box(look, reference);
    int named = -1;
    QList<int> words;
    for (const int i : texts(list)) if (place && named < 0 && list[i].name() == reference) named = i; else words.append(i);
    if (named >= 0) adoptStyle(list[named], *place);
    share(*v, words, isAcross(words, list, slide), list);
    out.setElements(list);
    return out;
}

RichText restyle(const RichText &text, const TextStyle &like)
{
    struct Trait { bool bold, italic; bool operator==(const Trait &) const = default; };
    struct Part { int from, length; ProColor color; Trait trait; int underline; };
    QList<Part> runs;
    QList<std::pair<ProColor, int>> colors;
    QList<std::pair<Trait, int>> traits;
    QList<std::pair<int, int>> lines;
    const auto count = [](auto &l, const auto &v, int n) { for (auto &x : l) if (x.first == v) { x.second += n; return; } l.append({v, n}); };
    text.each(0, text.length(), [&](int from, int length, const TextStyle &s) {
        if (QStringView(text.text).mid(from, length).trimmed().isEmpty()) return;
        const auto &c = s.character;
        const Trait t{fontbook::isBold(c.font), fontbook::isItalic(c.font)};
        runs.append({from, length, c.color, t, c.underline});
        count(colors, c.color, length); count(traits, t, length); count(lines, c.underline, length);
    });
    RichText out(text.text, like);
    if (runs.isEmpty()) return out;
    const auto common = [](const auto &l) { auto b = l.constBegin(); for (auto i = b; i != l.constEnd(); ++i) if (i->second > b->second) b = i; return b->first; };
    const auto color = common(colors);
    const auto trait = common(traits);
    const int line = common(lines);
    for (const auto &r : runs) out.apply(r.from, r.length, [&](TextStyle &s) {
        auto &c = s.character;
        if (!(r.color == color)) { c.color = r.color; c.fill.reset(); }
        if (!(r.trait == trait) && (r.trait.bold || r.trait.italic)) c.font = fontbook::withTraits(c.font, r.trait.bold || fontbook::isBold(c.font), r.trait.italic || fontbook::isItalic(c.font));
        if (r.underline != line) c.underline = r.underline;
    });
    return out;
}
void adoptStyle(ProElement &e, const ProElement &of, bool where)
{
    const auto words = e.rtf();
    const auto last = [](const WireMessage &m, int n) { const auto v = m.values(n); return v.isEmpty() ? std::nullopt : std::optional(v.last()); };
    const auto from = of.raw.message(1).value_or(WireMessage());
    e.raw.edit({1}, [&](WireMessage &g) {
        for (const int n : where ? std::initializer_list<int>{3, 4, 5, 7, 8, 9, 10, 11, 12, 14, 15} : std::initializer_list<int>{5, 9, 10, 11, 12, 14}) g.set(n, last(from, n));
        if (const auto text = from.message(13)) g.edit({13}, [&](WireMessage &m) { for (const int n : {3, 4, 6, 7, 8, 9, 10, 11, 12, 50001}) m.set(n, last(*text, n)); });
    });
    if (where) {
        e.raw.set(4, last(of.raw, 4)); e.raw.set(9, last(of.raw, 9));
        setBuildIn(e, buildIn(of)); setBuildOut(e, buildOut(of));
    }
    if (words && of.rtf()) { const auto look = RichText::baseStyle(of); restyle(RichText::parse(*words), look).store(e, look); }
}

} // namespace amvon::theming
