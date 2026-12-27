#include "Styling.h"
#include "Geometry.h"
#include "Hosts.h"
#include <cmath>

namespace amvon::editor {

// MARK: Letters
namespace letters {
QString family(const TextStyle &s)
{
    const QString &name = s.character.font;
    if (fontbook::isInstalled(name)) if (const QString f = fontbook::familyOf(name); !f.isEmpty()) return f;
    return name.section(u'-', 0, 0);
}
/// How heavy a face is, by its name: thin 1 … black 9.
static int weight(const QString &name)
{
    const QString n = name.section(u'-', -1).toLower();
    static const std::pair<const char *, int> words[]{{"ultralight", 2}, {"extralight", 2}, {"thin", 1}, {"light", 3}, {"medium", 5}, {"semibold", 6}, {"demi", 6}, {"extrabold", 8}, {"ultrabold", 8}, {"bold", 7}, {"heavy", 8}, {"black", 9}};
    for (const auto &[w, v] : words) if (n.contains(QLatin1String(w))) return v;
    return 4;
}
void setFamily(TextStyle &s, const QString &family)
{
    const QString old = s.character.font;
    const bool bold = fontbook::isBold(old), italic = fontbook::isItalic(old);
    const int heavy = weight(old);
    int best = 1000;
    QString name;
    for (const auto &f : fontbook::faces(family)) {
        const int away = (fontbook::isItalic(f.name) != italic ? 100 : 0) + (fontbook::isBold(f.name) != bold ? 50 : 0) + std::abs(weight(f.name) - heavy) + (f.title.contains(QStringLiteral("Condensed"), Qt::CaseInsensitive) ? 5 : 0);
        if (away < best) { best = away; name = f.name; }
    }
    if (!name.isEmpty()) s.character.font = name;
}
void setSize(TextStyle &s, double size) { s.character.size = qMax(1.0, size); }
void setBold(TextStyle &s, bool on) { if (isBold(s) != on) s.character.font = fontbook::withTraits(s.character.font, on, isItalic(s)); }
void setItalic(TextStyle &s, bool on) { if (isItalic(s) != on) s.character.font = fontbook::withTraits(s.character.font, isBold(s), on); }
void setList(TextStyle &s, const std::optional<QString> &format, int start)
{
    auto &p = s.paragraph;
    if (!format) { p.list = std::nullopt; p.headIndent = 0; p.firstIndent = 0; p.tabs.clear(); return; }
    p.list = ListStyle{*format, qMax(1, start)};
    // Room for the marker grows with the letters.
    const double inner = rounded(s.character.size * 0.25), outer = rounded(s.character.size * 0.9);
    p.firstIndent = 0; p.headIndent = outer;
    p.tabs = {{inner, 0}, {outer, 0}};
}
Marker marker(const ListStyle &l)
{
    const auto &all = RichText::listFormats();
    for (int i = 0; i < all.size(); ++i) if (const auto at = l.format.indexOf(all[i].first); at >= 0) return {i, l.format.left(at), l.format.mid(at + all[i].first.size())};
    return {};
}
QString format(const Marker &m) { return m.before + RichText::listFormats().value(qMax(0, m.kind)).first + m.after; }
QString markerText(const ListStyle &l, int item)
{
    const auto m = marker(l);
    const int n = qMax(1, l.start) + item;
    const QString kind = m.kind < 0 ? QString() : RichText::listFormats()[m.kind].first;
    static const QHash<QString, QString> signs{{"{box}", QString(QChar(0x25AB))}, {"{check}", QString(QChar(0x2713))}, {"{circle}", QString(QChar(0x25E6))}, {"{diamond}", QString(QChar(0x25C6))}, {"{disc}", QString(QChar(0x2022))}, {"{hyphen}", QString(QChar(0x2043))}, {"{square}", QString(QChar(0x25AA))}};
    if (const auto s = signs.constFind(kind); s != signs.constEnd()) return m.before + *s + m.after;
    QString t;
    if (kind.endsWith(QStringLiteral("alpha}"))) { for (int v = n; v > 0; v = (v - 1) / 26) t.prepend(QChar(u'a' + (v - 1) % 26)); }
    else if (kind.endsWith(QStringLiteral("roman}"))) {
        static const std::pair<int, const char *> r[]{{1000, "m"}, {900, "cm"}, {500, "d"}, {400, "cd"}, {100, "c"}, {90, "xc"}, {50, "l"}, {40, "xl"}, {10, "x"}, {9, "ix"}, {5, "v"}, {4, "iv"}, {1, "i"}};
        int v = n;
        for (const auto &[k, w] : r) while (v >= k) { t += QLatin1String(w); v -= k; }
    }
    else t = QString::number(n);
    return m.before + (kind.startsWith(QStringLiteral("{upper")) ? t.toUpper() : t) + m.after;
}
} // namespace letters

void restyle(ProElement &e, const Styling &change)
{
    auto t = RichText::styled(e);
    if (t.isEmpty()) { auto s = RichText::baseStyle(e); change(s); RichText().store(e, s); return; }
    t.apply(0, t.length(), change);
    t.store(e);
}
void settle(ProElement &e)
{
    if (e.textScaling() != ProElement::Scaling::Container || !isTextBox(e)) return;
    const TextLayout l(e);
    const auto m = margins(e);
    const double h = std::ceil(l.height + m.top + m.bottom);
    ProRect f = e.frame();
    if (l.height <= 0 || std::abs(h - f.height) <= 0.5) return;
    if (e.verticalAlignment() == ProElement::VerticalAlignment::Middle) f.y += (f.height - h) / 2;
    else if (e.verticalAlignment() == ProElement::VerticalAlignment::Bottom) f.y += f.height - h;
    f.height = h;
    place(e, f);
}
RichText retyped(const RichText &was, const QString &now, const TextStyle &empty)
{
    const QString &a = was.text;
    if (a == now) return was;
    qsizetype head = 0, tail = 0;
    while (head < a.size() && head < now.size() && a[head] == now[head]) ++head;
    while (tail < a.size() - head && tail < now.size() - head && a[a.size() - 1 - tail] == now[now.size() - 1 - tail]) ++tail;
    // Never cut a surrogate pair in half.
    if (head > 0 && a[head - 1].isHighSurrogate()) --head;
    if (tail > 0 && a[a.size() - tail].isLowSurrogate()) --tail;
    const int gone = int(a.size() - head - tail);
    const TextStyle look = was.isEmpty() ? empty : was.styleAt(int(gone > 0 ? head : qMax<qsizetype>(0, head - 1)));
    RichText out = was;
    out.replace(int(head), gone, RichText(now.mid(head, now.size() - head - tail), look));
    return out;
}

// MARK: Live text
namespace links {
QString title(LinkKind k)
{
    static const char *const t[]{"Current slide text", "Next slide text", "Current slide notes", "Next slide notes", "Another object", "Timer", "Clock", "Video countdown", "Audio countdown", "Timecode", "Group name", "Slide label", "Slide number", "Slides left", "Number of slides", "Presentation name", "Song credits", "Recording status"};
    return QString::fromLatin1(t[int(k)]);
}
QString sample(LinkKind k)
{
    switch (k) {
    case LinkKind::Timer: case LinkKind::VideoCountdown: case LinkKind::AudioCountdown: return QStringLiteral("0:00");
    case LinkKind::Clock: return QStringLiteral("12:00");
    case LinkKind::Timecode: return QStringLiteral("00:00:00:00");
    case LinkKind::SlideCount: case LinkKind::SlidesLeft: case LinkKind::SlideTotal: return QStringLiteral("1");
    default: return title(k);
    }
}
const QList<Section> &menu()
{
    using K = LinkKind;
    static const QList<Section> l{{QStringLiteral("Slide"), {K::SlideText, K::NextText, K::Notes, K::NextNotes, K::Element, K::Group, K::Label, K::SlideCount, K::SlidesLeft, K::SlideTotal}}, {QStringLiteral("Time"), {K::Timer, K::Clock, K::VideoCountdown, K::AudioCountdown, K::Timecode}}, {QStringLiteral("Other"), {K::Presentation, K::Credits, K::Recording}}};
    return l;
}
std::optional<LinkKind> kind(const WireMessage &l)
{
    using K = LinkKind;
    if (l.fields.isEmpty()) return std::nullopt;
    const int n = l.fields.first().number;
    const auto m = l.message(n).value_or(WireMessage());
    const qint64 a = m.integer(1).value_or(0), b = m.integer(2).value_or(0);
    switch (n) {
    case 2: return K::Element;
    case 3: return K::Timer;
    case 4: return K::Clock;
    case 10: if (b == 0) return a == 0 ? K::SlideText : K::NextText; if (b == 1) return a == 0 ? K::Notes : K::NextNotes; return std::nullopt;
    case 12: return K::VideoCountdown;
    case 23: return K::AudioCountdown;
    case 33: return K::Timecode;
    case 15: return a == 0 ? std::optional(K::Group) : std::nullopt;
    case 25: return a == 0 ? std::optional(K::Label) : std::nullopt;
    case 22: return a == 1 ? K::SlidesLeft : a == 2 ? K::SlideTotal : K::SlideCount;
    case 24: return K::Presentation;
    case 14: return K::Credits;
    case 20: return K::Recording;
    default: return std::nullopt;
    }
}
std::optional<LinkKind> kind(const ProElement &e) { const auto l = e.raw.has(6) ? textLink(e) : std::nullopt; return l ? kind(*l) : std::nullopt; }
WireMessage make(LinkKind k, const std::optional<ProReference> &target)
{
    WireMessage l, m;
    int n = 10;
    if (target && (k == LinkKind::Element || k == LinkKind::Timer)) { m.edit({1}, [&](WireMessage &r) { r.setString(1, target->id); }); m.setString(2, target->name); }
    switch (k) {
    case LinkKind::Element: n = 2; break;
    // Without a time format ProPresenter shows nothing. This is its own usual one, 05:00, and hours once there are any.
    case LinkKind::Timer: n = 3; m.edit({3}, [](WireMessage &f) { f.setInt(1, 3); f.setInt(2, 2); f.setInt(3, 2); }); m.setString(4, QStringLiteral("${timer}")); break;
    case LinkKind::Clock: n = 4; m.edit({5}, [](WireMessage &f) { f.setInt(3, 1); }); break;
    case LinkKind::SlideText: break;
    case LinkKind::NextText: m.setInt(1, 1); break;
    case LinkKind::Notes: m.setInt(2, 1); break;
    case LinkKind::NextNotes: m.setInt(1, 1); m.setInt(2, 1); break;
    case LinkKind::VideoCountdown: n = 12; break;
    case LinkKind::AudioCountdown: n = 23; break;
    case LinkKind::Timecode: n = 33; break;
    case LinkKind::Group: n = 15; break;
    case LinkKind::Label: n = 25; break;
    case LinkKind::SlideCount: n = 22; break;
    case LinkKind::SlidesLeft: n = 22; m.setInt(1, 1); break;
    case LinkKind::SlideTotal: n = 22; m.setInt(1, 2); break;
    case LinkKind::Presentation: n = 24; break;
    case LinkKind::Credits: n = 14; break;
    case LinkKind::Recording: n = 20; break;
    }
    l.setMessage(n, m);
    return l;
}
} // namespace links

// MARK: Whole slides
namespace slidetools {
void resize(ProSlide &s, const ProSize &size, bool scaling)
{
    const ProSize old = s.size();
    if (old == size || size.width < 1 || size.height < 1) return;
    s.setSize(size);
    if (!scaling || old.width <= 0 || old.height <= 0) return;
    const double kx = size.width / old.width, ky = size.height / old.height, k = qMin(kx, ky);
    auto list = s.elements();
    for (auto &e : list) {
        const auto f = e.frame();
        const bool keeps = isAspectLocked(e) || e.rotation() != 0 || (e.fillMedia() && !(f.width >= old.width && f.height >= old.height));
        const double w = f.width * (keeps ? k : kx), h = f.height * (keeps ? k : ky), cx = (f.x + f.width / 2) * kx, cy = (f.y + f.height / 2) * ky;
        place(e, {cx - w / 2, cy - h / 2, w, h});
        if (std::abs(k - 1) <= 1e-6) continue;
        const auto t = RichText::styled(e);
        if (!t.isEmpty()) t.scaled(k).store(e); else if (const auto z = e.fontSize()) e.setFontSize(*z * k);
        const auto m = margins(e);
        if (!(m == ProInsets())) setMargins(e, {m.left * k, m.right * k, m.top * k, m.bottom * k});
        if (e.strokeEnabled()) e.setStrokeWidth(e.strokeWidth() * k);
    }
    s.setElements(list);
    if (auto g = guides(s); !g.isEmpty()) { for (auto &one : g) one.position *= one.isVertical ? kx : ky; setGuides(s, g); }
}
void eachSlide(ProPresentation &p, const std::function<void(ProSlide &)> &change)
{
    for (auto &c : p.cues) if (auto s = c.slide()) { const auto old = *s; change(*s); if (!(*s == old)) c.setSlide(s); }
}
ProSlide apply(const ProSlide &theme, const ProSlide &slide, bool background)
{
    QHash<QString, ProElement> mine;
    for (const auto &e : slide.elements()) mine.insert(e.id(), e);
    ProSlide s = theming::apply(theme, slide);
    QHash<QString, QString> builds;
    auto list = s.elements();
    for (auto &e : list) {
        if (const auto was = mine.constFind(e.id()); was != mine.constEnd()) {
            // Builds that came with the theme get their own identity on every slide.
            const auto renew = [&](std::optional<ProBuild> b, const std::optional<ProBuild> &old, auto set) { if (!b || (old && old->id == b->id)) return; const QString n = newProID(); builds.insert(b->id, n); b->id = n; set(e, b); };
            renew(buildIn(e), buildIn(*was), setBuildIn);
            renew(buildOut(e), buildOut(*was), setBuildOut);
        } else {
            e = withNewIdentity(e, &builds);
            e.raw.setInt(4, 1); // came with a theme, so the next theme may replace it
        }
    }
    if (list != s.elements()) s.setElements(list);
    if (!builds.isEmpty()) { auto order = buildOrder(s); for (auto &id : order) id = builds.value(id, id); setBuildOrder(s, order); }
    if (background) { s.setDrawsBackground(theme.drawsBackground()); s.setBackground(theme.background()); }
    return s;
}
} // namespace slidetools

// MARK: New objects
QString newTextFont()
{
    static const QString name = fontbook::isInstalled(QStringLiteral("HelveticaNeue")) ? QStringLiteral("HelveticaNeue") : QStringLiteral("ArialMT");
    return name;
}
ProElement makeText(const QString &words, const ProRect &frame, const QString &name, double size)
{
    ProElement e(name, frame, QByteArray());
    e.raw.setInt(4, 2);
    TextStyle s;
    s.character.font = newTextFont();
    s.character.size = size;
    s.paragraph.alignment = ProElement::Alignment::Center;
    RichText(words, s).store(e, s);
    e.raw.edit({1, 13}, [](WireMessage &t) { t.edit({4}, [](WireMessage &m) { m.setReal(2, 315); m.setReal(3, 5); m.setReal(4, 5); m.setMessage(5, ProColor::black().raw()); m.setReal(6, 0.75); }); });
    setScroller(e, ProScroller());
    e.raw.edit({9}, [](WireMessage &m) { m.remove(1); });
    return e;
}
ProElement makeShape(const QString &name, const ProRect &frame)
{
    ProElement e(name, frame);
    e.raw.remove(4);
    e.setFillEnabled(true);
    fillWith(e, ProColor(0.18, 0.44, 0.60));
    e.setRtf(RichText().rtf());
    return e;
}
QString titleOf(const ProElement &e)
{
    if (const QString n = e.name(); !n.isEmpty()) return n;
    for (const auto &line : RichText::plain(e).split(u'\n')) if (!line.isEmpty()) return line;
    return isTextBox(e) ? QStringLiteral("Text") : e.fillMedia() ? QStringLiteral("Media") : QStringLiteral("Shape");
}
QString symbolOf(const ProElement &e)
{
    if (isTextBox(e)) return textLink(e) ? QStringLiteral("link") : QStringLiteral("textformat");
    if (const auto m = e.fillMedia()) return m->content() == ProMedia::Content::Video ? QStringLiteral("film") : QStringLiteral("photo");
    switch (shape(e).kind) {
    case ProShape::Kind::Ellipse: return QStringLiteral("circle");
    case ProShape::Kind::Triangle: case ProShape::Kind::RightTriangle: return QStringLiteral("triangle");
    case ProShape::Kind::Rhombus: return QStringLiteral("diamond");
    case ProShape::Kind::Star: return QStringLiteral("star");
    case ProShape::Kind::Polygon: return QStringLiteral("hexagon");
    case ProShape::Kind::Arrow: case ProShape::Kind::DoubleArrow: return QStringLiteral("arrow.right");
    case ProShape::Kind::Custom: return isPathClosed(e) ? QStringLiteral("scribble") : QStringLiteral("line.diagonal");
    default: return QStringLiteral("rectangle");
    }
}

} // namespace amvon::editor
