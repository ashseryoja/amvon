#include "MaskArt.h"
#include "Render/SlideRenderer.h"
#include <QFileInfo>
#include <cmath>

namespace amvon::maskart {

static const QString openingName = QStringLiteral("Opening: ");
static ProRect rounded(double x, double y, double w, double h) { return {std::round(x), std::round(y), std::round(w), std::round(h)}; }

QString title(Shape s) { switch (s) { case Shape::Rectangle: break; case Shape::Rounded: return QStringLiteral("Rounded rectangle"); case Shape::Ellipse: return QStringLiteral("Ellipse"); case Shape::Triangle: return QStringLiteral("Triangle"); } return QStringLiteral("Rectangle"); }
QString symbol(Shape s) { switch (s) { case Shape::Rectangle: break; case Shape::Rounded: return QStringLiteral("rectangle.roundedtop"); case Shape::Ellipse: return QStringLiteral("circle"); case Shape::Triangle: return QStringLiteral("triangle"); } return QStringLiteral("rectangle"); }
ProShape outline(Shape s)
{
    ProShape p;
    switch (s) {
    case Shape::Rectangle: break;
    case Shape::Rounded: p.kind = ProShape::Kind::Rounded; p.radius = 0.2; break;
    case Shape::Ellipse: p.kind = ProShape::Kind::Ellipse; break;
    case Shape::Triangle: p.kind = ProShape::Kind::Triangle; break;
    }
    return p;
}
ProSlide slide(const MaskSpec &m) { return m.slide.isEmpty() ? empty({1920, 1080}) : ProSlide::parse(m.slide).value_or(empty({1920, 1080})); }
ProSlide empty(const ProSize &size) { ProSlide s(size); s.setDrawsBackground(false); return s; }

ProElement cover(Shape s, const ProRect &frame)
{
    ProElement e(title(s), frame);
    setShape(e, outline(s));
    e.setFillEnabled(true);
    e.setFillColor(ProColor::black());
    return e;
}
ProElement opening(Shape s, const ProRect &frame, const ProSize &canvas)
{
    ProElement e(openingName + title(s), frame);
    e.setFillEnabled(true);
    e.setFillColor(ProColor::black());
    fitOpening(e, canvas);
    return e;
}
std::optional<Shape> openingShape(const ProElement &e)
{
    const auto n = e.name();
    if (n.startsWith(openingName)) for (const auto s : allShapes) if (n == openingName + title(s)) return s;
    return std::nullopt;
}
std::optional<Shape> coverShape(const ProElement &e) { const auto k = shape(e).kind; for (const auto s : allShapes) if (outline(s).kind == k) return s; return std::nullopt; }
void reshape(ProElement &e, Shape s, const ProSize &canvas)
{
    if (openingShape(e)) { e.setName(openingName + title(s)); fitOpening(e, canvas); }
    else { setShape(e, outline(s)); e.setName(title(s)); }
}
void fitOpening(ProElement &e, const ProSize &canvas)
{
    const auto s = openingShape(e);
    const auto f = e.frame();
    const auto hole = s ? outline(*s).outline(f.width, f.height) : std::nullopt;
    if (!hole || hole->isEmpty()) return;
    const double w = qMax(f.width, 1.0), h = qMax(f.height, 1.0), far = 1; // a whole canvas of spare room on each side, for moving
    const double x0 = (-far * canvas.width - f.x) / w, x1 = ((1 + far) * canvas.width - f.x) / w, y0 = (-far * canvas.height - f.y) / h, y1 = ((1 + far) * canvas.height - f.y) / h;
    const auto p = [](double x, double y) { return ProPathPoint{x, y, x, y, x, y}; };
    // Counterclockwise outside, clockwise inside: the middle stays empty. The bridge between them has no width.
    const auto first = hole->first();
    auto ring = *hole;
    ring[0].inX = first.x; ring[0].inY = first.y;
    auto end = first;
    end.outX = first.x; end.outY = first.y;
    const auto gate = p(first.x, y0);
    QList<ProPathPoint> l{gate, p(x0, y0), p(x0, y1), p(x1, y1), p(x1, y0), gate};
    l += ring;
    l.append(end);
    setPath(e, l, true);
}
void resize(ProElement &e, const ProRect &f, const ProSize &canvas) { if (openingShape(e)) { e.setFrame(f); fitOpening(e, canvas); } else place(e, f); }

std::optional<ProElement> picture(const QString &path, const ProSize &canvas)
{
    const auto i = ImageCache::shared().image(path);
    if (i.isNull()) return std::nullopt;
    const double k = qMin(canvas.width / i.width(), canvas.height / i.height()), w = i.width() * k, h = i.height() * k;
    ProElement e(QFileInfo(path).completeBaseName(), rounded((canvas.width - w) / 2, (canvas.height - h) / 2, w, h));
    e.setFillEnabled(true);
    e.setFillMedia(ProMedia(QUrl::fromLocalFile(path), ProMedia::Content::Image, {double(i.width()), double(i.height())}));
    return e;
}
QList<Starter> starters(const ProSize &s)
{
    const double w = s.width, h = s.height, side = qMin(w, h) * 0.9, bar = std::round((h - w / 2.39) / 2);
    QList<Starter> l{{QStringLiteral("Round opening"), {opening(Shape::Ellipse, rounded((w - side) / 2, (h - side) / 2, side, side), s)}},
                     {QStringLiteral("Frame"), {opening(Shape::Rounded, rounded(w * 0.05, h * 0.05, w * 0.9, h * 0.9), s)}},
                     {QStringLiteral("Left half only"), {cover(Shape::Rectangle, {w / 2, 0, w / 2, h})}}, {QStringLiteral("Right half only"), {cover(Shape::Rectangle, {0, 0, w / 2, h})}}};
    Starter wide{QStringLiteral("Wide picture, black bars"), {}};
    if (bar > 0) wide.parts = {cover(Shape::Rectangle, {0, 0, w, bar}), cover(Shape::Rectangle, {0, h - bar, w, bar})};
    l.append(wide);
    return l;
}

} // namespace amvon::maskart
