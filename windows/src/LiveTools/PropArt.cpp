#include "PropArt.h"
#include "Render/SlideRenderer.h"
#include <QFileInfo>
#include <cmath>

namespace amvon::propArt {

QString title(Shape s) { return s == Shape::Rectangle ? QStringLiteral("Rectangle") : s == Shape::Ellipse ? QStringLiteral("Ellipse") : QStringLiteral("Rounded rectangle"); }
QString symbol(Shape s) { return s == Shape::Rectangle ? QStringLiteral("rectangle") : s == Shape::Ellipse ? QStringLiteral("circle") : QStringLiteral("rectangle.roundedtop"); }

ProSize canvas(const Workspace &ws) { for (const auto &s : ws.screens.items()) if (!s.isStage) return s.size; return {}; }
ProSlide slide(const QByteArray &data) { const auto s = data.isEmpty() ? std::nullopt : ProSlide::parse(data); return s ? *s : ProSlide(ProSize()); }
static ProSlide holding(const QList<ProElement> &e, const ProSize &size) { ProSlide s(size); s.setElements(e); return s; }

ProSlide text(const QString &words, const ProSize &size)
{
    ProElement e(QStringLiteral("Text"), {std::round(size.width * 0.05), std::round(size.height * 0.8), std::round(size.width * 0.9), std::round(size.height * 0.12)}, QByteArray());
    TextStyle t;
    t.character.size = std::round(64 * size.height / 1080);
    t.paragraph.alignment = ProElement::Alignment::Center;
    RichText(words, t).store(e, t);
    e.setTextScaling(ProElement::Scaling::FontDown);
    e.setTextShadowEnabled(true);
    return holding({e}, size);
}
ProSlide shape(Shape s, const ProSize &size)
{
    const double side = std::round(size.height * 0.3), wide = std::round(side * 1.6);
    ProElement e(title(s), {std::round((size.width - wide) / 2), std::round((size.height - side) / 2), wide, side});
    setShape(e, s);
    e.setFillEnabled(true);
    e.setFillColor(ProColor(1, 1, 1, 0.9));
    return holding({e}, size);
}
std::optional<ProSlide> image(const QString &path, const ProSize &size)
{
    const QImage p = ImageCache::shared().image(path);
    if (p.isNull()) return std::nullopt;
    const double k = qMin(1.0, qMin(size.width / 3 / p.width(), size.height / 3 / p.height())), w = std::round(p.width() * k), h = std::round(p.height() * k);
    ProElement e(QFileInfo(path).completeBaseName(), placed({0, 0, w, h}, {2, 2}, size));
    e.setFillEnabled(true);
    e.setFillMedia(ProMedia(QUrl::fromLocalFile(path), ProMedia::Content::Image, ProSize{double(p.width()), double(p.height())}));
    return holding({e}, size);
}
ProSlide copy(const ProSlide &s, bool withBackground)
{
    ProSlide out = s;
    out.setId(newProID());
    out.setNotesRTF({});
    if (!withBackground) out.setDrawsBackground(false);
    return out;
}

std::optional<Shape> shapeOf(const ProElement &e)
{
    switch (amvon::shape(e).kind) {
    case ProShape::Kind::Rectangle: return Shape::Rectangle;
    case ProShape::Kind::Ellipse: return Shape::Ellipse;
    case ProShape::Kind::Rounded: return Shape::Rounded;
    default: return std::nullopt;
    }
}
void setShape(ProElement &e, Shape s)
{
    ProShape p;
    p.kind = s == Shape::Rectangle ? ProShape::Kind::Rectangle : s == Shape::Ellipse ? ProShape::Kind::Ellipse : ProShape::Kind::Rounded;
    p.radius = 0.3;
    amvon::setShape(e, p);
}
QString title(Spot s)
{
    static const char *const names[3][3] = {{"Top left", "Top", "Top right"}, {"Left", "Centre", "Right"}, {"Bottom left", "Bottom", "Bottom right"}};
    return QString::fromLatin1(names[qBound(0, s.y, 2)][qBound(0, s.x, 2)]);
}
ProRect placed(const ProRect &f, Spot s, const ProSize &size)
{
    const double m = std::round(size.height * 0.05);
    auto at = [m](int i, double length, double full) { return i == 0 ? qMin(m, qMax(0.0, full - length)) : i == 1 ? std::round((full - length) / 2) : qMax(full - length - m, 0.0); };
    return {at(s.x, f.width, size.width), at(s.y, f.height, size.height), f.width, f.height};
}

TextStyle style(const ProElement &e) { const auto t = RichText::styled(e); return t.isEmpty() ? RichText::baseStyle(e) : t.styleAt(0); }
void setText(ProElement &e, const QString &words)
{
    if (RichText::plain(e) == words) return;
    const auto s = style(e);
    RichText(words, s).store(e, s);
}
void restyle(ProElement &e, const std::function<void(TextStyle &)> &change)
{
    auto t = RichText::styled(e);
    auto base = style(e);
    change(base);
    if (!t.isEmpty()) t.apply(0, t.length(), change);
    t.store(e, base);
}
void setFamily(ProElement &e, const QString &family)
{
    const auto faces = fontbook::faces(family);
    if (faces.isEmpty()) return;
    restyle(e, [&](TextStyle &s) {
        const bool bold = fontbook::isBold(s.character.font), italic = fontbook::isItalic(s.character.font);
        QString plain;
        for (const auto &f : faces) if (!fontbook::isBold(f.name) && !fontbook::isItalic(f.name)) { plain = f.name; if (f.title == u"Regular" || f.title == u"Roman") break; }
        s.character.font = fontbook::withTraits(plain.isEmpty() ? faces.first().name : plain, bold, italic);
    });
}
void setBold(ProElement &e, bool bold) { restyle(e, [bold](TextStyle &s) { s.character.font = fontbook::withTraits(s.character.font, bold, fontbook::isItalic(s.character.font)); }); }
void setSize(ProElement &e, double size) { restyle(e, [size](TextStyle &s) { s.character.size = size; }); }
void setColor(ProElement &e, const ProColor &c) { restyle(e, [c](TextStyle &s) { s.character.color = c; }); }
void setAlignment(ProElement &e, ProElement::Alignment a) { restyle(e, [a](TextStyle &s) { s.paragraph.alignment = a; }); }

Link link(const ProElement &e, const QList<TimerSpec> &timers)
{
    const auto l = textLink(e);
    if (!l) return {};
    if (l->has(4)) return {Link::Kind::Clock, {}};
    if (const auto t = l->message(3)) {
        const QString id = t->message(1).value_or(WireMessage()).string(1).value_or(QString()), name = t->string(2).value_or(QString());
        for (const auto &x : timers) if (sameID(amvon::text(x.id), id)) return {Link::Kind::Timer, x.id};
        for (const auto &x : timers) if (x.name == name) return {Link::Kind::Timer, x.id};
    }
    return {Link::Kind::Other, {}};
}
void setLink(ProElement &e, const Link &l, const QList<TimerSpec> &timers)
{
    if (l.kind == Link::Kind::Other) return;
    if (l.kind == Link::Kind::None) { setTextLink(e, {}); return; }
    WireMessage m;
    if (l.kind == Link::Kind::Clock) m.setMessage(4, WireMessage());
    else m.edit({3}, [&](WireMessage &t) {
        t.setMessage(1, uuidMessage(amvon::text(l.timer)));
        for (const auto &x : timers) if (x.id == l.timer) t.setString(2, x.name);
    });
    setTextLink(e, m);
}
bool showsClock(const ProSlide &s) { for (const auto &e : s.elements()) if (const auto l = textLink(e); l && l->has(4)) return true; return false; }

} // namespace amvon::propArt

namespace amvon::timerArt {

static void link(ProElement &e, const TimerSpec *t)
{
    WireMessage m, x;
    if (t) { x.setMessage(1, uuidMessage(text(t->id))); x.setString(2, t->name); }
    m.setMessage(3, x);
    setTextLink(e, m);
}
bool isTimer(const ProElement &e) { const auto l = textLink(e); return l && l->has(3); }
static bool isOpen(const ProElement &e)
{
    const auto l = textLink(e);
    const auto t = l ? l->message(3) : std::nullopt;
    return t && t->message(1).value_or(WireMessage()).string(1).value_or(QString()).isEmpty() && t->string(2).value_or(QString()).isEmpty();
}
ProSlide standard(const ProSize &size)
{
    static QHash<std::pair<double, double>, ProSlide> made;
    auto &s = made[{size.width, size.height}];
    if (!s.raw.isEmpty()) return s;
    s = propArt::text(sample, size);
    auto e = s.elements().first();
    const double w = std::round(size.width * 0.7), h = std::round(size.height * 0.4);
    e.setName(QStringLiteral("Timer"));
    e.setFrame({std::round((size.width - w) / 2), std::round((size.height - h) / 2), w, h});
    propArt::restyle(e, [&](TextStyle &t) { t.character.size = std::round(320 * size.height / 1080); t.character.font = fontbook::withTraits(t.character.font, true, false); });
    link(e, nullptr);
    s.setElements({e});
    return s;
}
ProSlide slide(const TimerLook &look, const ProSize &size) { return look.slide ? propArt::slide(*look.slide) : standard(size); }
static ProSlide changed(const ProSlide &s, const std::function<void(ProElement &)> &f)
{
    ProSlide o = s;
    auto l = s.elements();
    for (auto &e : l) if (isOpen(e)) f(e);
    o.setElements(l);
    return o;
}
ProSlide slide(const TimerLook &look, const TimerSpec &t, const ProSize &size) { return changed(slide(look, size), [&](ProElement &e) { link(e, &t); }); }
ProSlide shown(const ProSlide &s, const QString &digits) { return changed(s, [&](ProElement &e) { propArt::setText(e, digits); }); }
ProSlide repaired(const ProSlide &s)
{
    auto l = s.elements();
    for (const auto &e : l) if (isOpen(e)) return s;
    qsizetype i = -1;
    for (qsizetype k = 0; i < 0 && k < l.size(); ++k) if (isTimer(l[k])) i = k;
    for (qsizetype k = 0; i < 0 && k < l.size(); ++k) if (isTextBox(l[k])) i = k;
    if (i >= 0) link(l[i], nullptr); else l += standard(s.size()).elements();
    ProSlide o = s;
    o.setElements(l);
    return o;
}

} // namespace amvon::timerArt
