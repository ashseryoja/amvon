#include "ElementStyle.h"
#include "RichText.h"
#include <cmath>
#include <numbers>

namespace amvon {

static WireMessage make(const std::function<void(WireMessage &)> &f) { WireMessage m; f(m); return m; }
static std::optional<WireMessage> value(const ProElement &e, std::initializer_list<int> path) { return e.raw.at(path); }
void setNonZero(WireMessage &m, int n, double v) { m.setReal(n, v == 0 ? std::nullopt : std::optional<double>(v)); }
void setNonZeroInt(WireMessage &m, int n, qint64 v) { m.setInt(n, v == 0 ? std::nullopt : std::optional<qint64>(v)); }
template<class E> static E choice(std::optional<qint64> v, int last, E other = E(0)) { return v && *v >= 0 && *v <= last ? E(*v) : other; }

// MARK: Values
ProGradient ProGradient::from(const WireMessage &raw)
{
    ProGradient g;
    g.kind = choice<Kind>(raw.integer(1), 2); g.angle = raw.real(2).value_or(0); g.length = raw.real(3).value_or(1);
    g.stops.clear();
    bool same = true;
    for (const auto &m : raw.messages(4)) {
        g.stops.append({m.message(1) ? ProColor(*m.message(1)) : ProColor::black(), m.real(2).value_or(0), m.real(3).value_or(0.5)});
        same = same && g.stops.last().position == g.stops.first().position;
    }
    // Many files store no positions at all: the stops are then spread evenly.
    if (g.stops.size() > 1 && same) for (int i = 0; i < g.stops.size(); ++i) g.stops[i].position = double(i) / double(g.stops.size() - 1);
    return g;
}
WireMessage ProGradient::raw(const std::optional<WireMessage> &over) const
{
    WireMessage m = over.value_or(WireMessage());
    if (over && from(m) == *this) return m;
    setNonZeroInt(m, 1, int(kind)); setNonZero(m, 2, angle); m.setReal(3, length);
    const auto had = m.messages(4);
    QList<WireMessage> all;
    for (int i = 0; i < stops.size(); ++i) { WireMessage r = had.value(i); r.setMessage(1, stops[i].color.raw()); setNonZero(r, 2, stops[i].position); r.setReal(3, stops[i].blend); all.append(r); }
    m.setMessages(4, all);
    return m;
}
bool ProShape::operator==(const ProShape &o) const
{
    if (kind != o.kind) return false;
    switch (kind) {
    case Kind::Star: return points == o.points && inner == o.inner;
    case Kind::Polygon: return points == o.points;
    case Kind::Arrow: case Kind::DoubleArrow: return x == o.x && y == o.y;
    case Kind::Rounded: return radius == o.radius;
    default: return true;
    }
}
ProShape ProShape::from(const std::optional<WireMessage> &raw)
{
    ProShape s;
    if (!raw) return s;
    const auto k = raw->integer(1).value_or(1);
    s.kind = k >= 1 && k <= 11 ? Kind(k) : Kind::Rectangle;
    switch (s.kind) {
    case Kind::Star: { const auto m = raw->message(4).value_or(WireMessage()); s.points = int(qMax<qint64>(3, m.integer(2).value_or(5))); s.inner = m.real(1).value_or(0.4); break; }
    case Kind::Polygon: s.points = int(qMax<qint64>(3, raw->message(3).value_or(WireMessage()).integer(1).value_or(6))); break;
    case Kind::Arrow: case Kind::DoubleArrow: { const auto m = raw->at({5, 1}).value_or(WireMessage()); s.x = m.real(1).value_or(s.kind == Kind::Arrow ? 0.6 : 0.75); s.y = m.real(2).value_or(0.25); break; }
    case Kind::Rounded: s.radius = raw->message(2).value_or(WireMessage()).real(1).value_or(0.2); break;
    default: break;
    }
    return s;
}
void ProShape::write(WireMessage &m) const
{
    m.setInt(1, int(kind));
    for (int n = 2; n <= 5; ++n) m.remove(n);
    switch (kind) {
    case Kind::Rounded: m.edit({2}, [&](WireMessage &o) { o.setReal(1, radius); }); break;
    case Kind::Polygon: m.edit({3}, [&](WireMessage &o) { o.setInt(1, points); }); break;
    case Kind::Star: m.edit({4}, [&](WireMessage &o) { o.setReal(1, inner); o.setInt(2, points); }); break;
    case Kind::Arrow: case Kind::DoubleArrow: m.edit({5, 1}, [&](WireMessage &o) { o.setReal(1, x); o.setReal(2, y); }); break;
    default: break;
    }
}
std::optional<QList<ProPathPoint>> ProShape::outline(double width, double height) const
{
    using P = std::pair<double, double>;
    const auto line = [](const QList<P> &p) { QList<ProPathPoint> o; for (const auto &[a, b] : p) o.append({a, b, a, b, a, b}); return o; };
    const auto ring = [&](int n, const std::function<double(int)> &r) {
        QList<P> p;
        double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
        for (int i = 0; i < n; ++i) { const double a = -std::numbers::pi / 2 + 2 * std::numbers::pi * i / n; p.append({std::cos(a) * r(i), std::sin(a) * r(i)}); x0 = qMin(x0, p.last().first); x1 = qMax(x1, p.last().first); y0 = qMin(y0, p.last().second); y1 = qMax(y1, p.last().second); }
        // Fill the box exactly, so handles and snapping match what is visible.
        for (auto &q : p) q = {(q.first - x0) / (x1 - x0), (q.second - y0) / (y1 - y0)};
        return line(p);
    };
    const double c = 0.5 * (1 - 0.5522847498);
    switch (kind) {
    case Kind::Custom: return std::nullopt;
    case Kind::Rectangle: return line({{0, 0}, {1, 0}, {1, 1}, {0, 1}});
    case Kind::Triangle: return line({{0.5, 0}, {1, 1}, {0, 1}});
    case Kind::RightTriangle: return line({{0, 0}, {1, 1}, {0, 1}});
    case Kind::Rhombus: return line({{0.5, 0}, {1, 0.5}, {0.5, 1}, {0, 0.5}});
    case Kind::Ellipse: return QList<ProPathPoint>{{0.5, 0, c, 0, 1 - c, 0}, {1, 0.5, 1, c, 1, 1 - c}, {0.5, 1, 1 - c, 1, c, 1}, {0, 0.5, 0, 1 - c, 0, c}};
    case Kind::Polygon: return ring(qMax(3, points), [](int) { return 1.0; });
    case Kind::Star: return ring(qMax(3, points) * 2, [&](int i) { return i % 2 == 0 ? 1.0 : qMax(0.02, inner); });
    case Kind::Arrow: return line({{0, y}, {x, y}, {x, 0}, {1, 0.5}, {x, 1}, {x, 1 - y}, {0, 1 - y}});
    case Kind::DoubleArrow: return line({{0, 0.5}, {1 - x, 0}, {1 - x, y}, {x, y}, {x, 0}, {1, 0.5}, {x, 1}, {x, 1 - y}, {1 - x, 1 - y}, {1 - x, 1}});
    case Kind::Rounded: {
        const double d = qBound(0.0, radius, 0.5) * qMin(width, height), u = d / qMax(width, 0.001), v = d / qMax(height, 0.001), k = 1 - 0.5522847498;
        return QList<ProPathPoint>{{u, 0, u * k, 0, u, 0}, {1 - u, 0, 1 - u, 0, 1 - u * k, 0}, {1, v, 1, v * k, 1, v}, {1, 1 - v, 1, 1 - v, 1, 1 - v * k}, {1 - u, 1, 1 - u * k, 1, 1 - u, 1}, {u, 1, u, 1, u * k, 1}, {0, 1 - v, 0, 1 - v * k, 0, 1 - v}, {0, v, 0, v, 0, v * k}};
    }
    }
    return std::nullopt;
}
ProBuild ProBuild::from(const WireMessage &m)
{
    ProBuild b;
    b.id = m.message(1).value_or(WireMessage()).string(1).value_or(QString());
    b.start = choice<Start>(m.integer(3), 3); b.delay = m.real(4).value_or(0);
    b.transition = m.message(5) ? transitionFrom(*m.message(5)) : Transition{Transition::Kind::Cut, 0};
    return b;
}
WireMessage ProBuild::raw(const std::optional<WireMessage> &over, const QString &element) const
{
    WireMessage m = over.value_or(WireMessage());
    m.setMessage(1, uuidMessage(id)); m.setMessage(2, uuidMessage(element)); setNonZeroInt(m, 3, int(start)); setNonZero(m, 4, delay);
    m.setMessage(5, transitionRaw(transition, m.message(5)));
    return m;
}
ProVisibility ProVisibility::from(const WireMessage &m)
{
    ProVisibility v;
    v.mode = choice<Mode>(m.integer(1), 2);
    for (const auto &c : m.messages(2)) {
        Condition o;
        const auto f = c.fields.isEmpty() ? std::nullopt : c.message(c.fields.first().number);
        const auto playing = [&](int n) { return choice<Playing>(f->integer(n), 5); };
        const auto id = [&] { return f->message(1).value_or(WireMessage()).string(1).value_or(QString()); };
        switch (f ? c.fields.first().number : 0) {
        case 1: o.kind = Condition::Kind::Element; o.id = id(); o.name = f->string(2).value_or(QString()); o.on = f->integer(3).value_or(0) == 0; break;
        case 2: o.kind = Condition::Kind::Timer; o.id = id(); o.name = f->string(2).value_or(QString()); o.playing = playing(3); break;
        case 3: o.kind = Condition::Kind::Video; o.playing = playing(1); break;
        case 4: o.kind = Condition::Kind::Recording; o.on = f->integer(1).value_or(0) == 0; break;
        case 5: o.kind = Condition::Kind::VideoInput; o.index = int(f->integer(1).value_or(0)); o.on = f->integer(2).value_or(0) == 0; break;
        case 6: o.kind = Condition::Kind::Audio; o.playing = playing(1); break;
        default: o.kind = Condition::Kind::Other; o.other = c.encoded();
        }
        v.conditions.append(o);
    }
    return v;
}
WireMessage ProVisibility::raw() const
{
    WireMessage m;
    setNonZeroInt(m, 1, int(mode));
    QList<WireMessage> all;
    for (const auto &c : conditions) {
        WireMessage v;
        int n = 1;
        switch (c.kind) {
        case Condition::Kind::Element: v.setMessage(1, uuidMessage(c.id)); v.setString(2, c.name); setNonZeroInt(v, 3, c.on ? 0 : 1); break;
        case Condition::Kind::Timer: n = 2; v.setMessage(1, uuidMessage(c.id)); v.setString(2, c.name); setNonZeroInt(v, 3, int(c.playing)); break;
        case Condition::Kind::Video: n = 3; setNonZeroInt(v, 1, int(c.playing)); break;
        case Condition::Kind::Recording: n = 4; setNonZeroInt(v, 1, c.on ? 0 : 1); break;
        case Condition::Kind::VideoInput: n = 5; setNonZeroInt(v, 1, c.index); setNonZeroInt(v, 2, c.on ? 0 : 1); break;
        case Condition::Kind::Audio: n = 6; setNonZeroInt(v, 1, int(c.playing)); break;
        case Condition::Kind::Other: all.append(WireMessage::parse(c.other).value_or(WireMessage())); continue;
        }
        all.append(make([&](WireMessage &o) { o.setMessage(n, v); }));
    }
    m.setMessages(2, all);
    return m;
}

// MARK: Transitions
namespace {
/// Identifiers other programs use for the same movement.
struct Effect { Transition::Kind kind; const char *id, *name, *category; int direction; };
const char *const push = "B400F82E-CF9D-4700-89FD-F3889DAA06C5";
const Effect effects[] = {
    {Transition::Kind::Cut, "AB29D07B-E9E2-4E0A-93BD-AD3EA58120FA", "Cut", "None", 0}, {Transition::Kind::Dissolve, "EC52A828-AD85-4602-B70C-1DEE7C904DB6", "Dissolve", "Dissolves", 0},
    {Transition::Kind::FadeThroughBlack, "01E95287-E84D-4638-9E28-18C8735ABE47", "Fade Black", "Dissolves", 0}, {Transition::Kind::Wipe, "7084A71F-C12C-4EEA-8D90-A2D30FB0B256", "Wipe", "Wipes", 8},
    {Transition::Kind::SlideLeft, push, "Push", "Movements", 8}, {Transition::Kind::SlideRight, push, "Push", "Movements", 32}, {Transition::Kind::SlideUp, push, "Push", "Movements", 2}, {Transition::Kind::SlideDown, push, "Push", "Movements", 128},
    {Transition::Kind::Zoom, "928B442C-4912-42F6-B526-60921E0F0D40", "Zoom In", "Blurs", 16}};
}
Transition transitionFrom(const WireMessage &m)
{
    const auto effect = m.message(3);
    const QString id = effect ? effect->string(4).value_or(QString()) : QString();
    qint64 way = 0;
    if (effect) for (const auto &v : effect->messages(7)) if (const auto d = v.message(6); d && d->integer(1)) { way = *d->integer(1); break; }
    const Effect *found = nullptr;
    for (const auto &e : effects) if (id == QLatin1String(e.id) && (!found || e.direction == way) && !(found && found->direction == way)) found = &e;
    const auto kind = found ? found->kind : effect ? Transition::Kind::Dissolve : Transition::Kind::Cut;
    return {kind, kind == Transition::Kind::Cut ? 0 : m.real(1).value_or(0.6)};
}
WireMessage transitionRaw(const Transition &t, const std::optional<WireMessage> &over)
{
    if (over && transitionFrom(*over) == t) return *over;
    WireMessage m = over.value_or(WireMessage());
    if (!over || transitionFrom(m).kind != t.kind)
        for (const auto &e : effects) if (e.kind == t.kind) {
            const QString name = QLatin1String(e.name);
            m.setMessage(3, make([&](WireMessage &f) {
                f.setMessage(1, uuidMessage(newProID())); f.setBool(2, t.kind != Transition::Kind::Cut); f.setString(3, name); f.setString(4, QLatin1String(e.id)); f.setString(5, name); f.setString(6, QLatin1String(e.category));
                if (e.direction) f.setMessages(7, {make([&](WireMessage &v) {
                    v.setString(1, QStringLiteral("Direction")); v.setString(2, QStringLiteral("Direction of ") + name);
                    v.edit({6}, [&](WireMessage &d) { d.setInt(1, e.direction); d.setInt(2, 2); d.setInt(3, name == u"Push" ? 170 : name == u"Wipe" ? 495 : 511); });
                })});
            }));
            break;
        }
    m.setReal(1, t.kind == Transition::Kind::Cut ? std::nullopt : std::optional<double>(t.duration));
    return m;
}

// MARK: Object
bool isTextBox(const ProElement &e)
{
    const auto rtf = e.rtf();
    return rtf && ((e.raw.integer(4).value_or(0) & 2) || !RichText::parse(*rtf).text.isEmpty());
}
bool flippedHorizontally(const ProElement &e) { return e.g().integer(15).value_or(0) & 2; }
bool flippedVertically(const ProElement &e) { return e.g().integer(15).value_or(0) & 1; }
void setFlipped(ProElement &e, bool h, bool v) { e.raw.edit({1}, [&](WireMessage &m) { setNonZeroInt(m, 15, (h ? 2 : 0) + (v ? 1 : 0)); }); }
bool isAspectLocked(const ProElement &e) { return e.g().boolean(7); }
void setAspectLocked(ProElement &e, bool v) { e.raw.edit({1}, [&](WireMessage &m) { m.setBool(7, v); }); }
ProShape shape(const ProElement &e) { return ProShape::from(value(e, {1, 8, 3})); }
bool isPathClosed(const ProElement &e) { const auto m = value(e, {1, 8}); return !m || m->boolean(1); }
void setShape(ProElement &e, const ProShape &s) { if (const auto p = s.outline(e.frame().width, e.frame().height)) setPath(e, *p, true, s); }
void setPath(ProElement &e, const QList<ProPathPoint> &points, bool closed, const ProShape &s)
{
    e.raw.edit({1, 8}, [&](WireMessage &m) {
        const auto had = m.messages(2);
        m.setBool(1, closed);
        QList<WireMessage> all;
        for (int i = 0; i < points.size(); ++i) {
            const auto &p = points[i];
            WireMessage r = had.value(i);
            const auto put = [&](int n, double x, double y) { r.edit({n}, [&](WireMessage &o) { setNonZero(o, 1, x); setNonZero(o, 2, y); }); };
            put(1, p.x, p.y); put(2, p.inX, p.inY); put(3, p.outX, p.outY);
            r.setBool(4, p.isCurved());
            all.append(r);
        }
        m.setMessages(2, all);
        m.edit({3}, [&](WireMessage &o) { s.write(o); });
    });
}
void place(ProElement &e, const ProRect &f)
{
    const auto was = e.frame();
    e.setFrame(f);
    if (const auto s = shape(e); s.kind == ProShape::Kind::Rounded && (was.width != f.width || was.height != f.height)) setShape(e, s);
}
std::optional<ProGradient> fillGradient(const ProElement &e) { const auto m = value(e, {1, 9, 2}); return m ? std::optional(ProGradient::from(*m)) : std::nullopt; }
void setFillGradient(ProElement &e, const std::optional<ProGradient> &g)
{
    e.raw.edit({1, 9}, [&](WireMessage &m) { m.setMessage(2, g ? std::optional(g->raw(m.message(2))) : std::nullopt); if (g) for (int n : {1, 3, 5}) m.remove(n); });
}
void fillWith(ProElement &e, const ProColor &c) { e.setFillColor(c); e.raw.edit({1, 9}, [](WireMessage &m) { m.remove(2); m.remove(5); }); }
void fillWith(ProElement &e, const ProMedia &p) { e.setFillMedia(p); e.raw.edit({1, 9}, [](WireMessage &m) { m.remove(2); m.remove(5); }); }
int strokeStyle(const ProElement &e) { return int(value(e, {1, 10}).value_or(WireMessage()).integer(1).value_or(0)); }
void setStrokeStyle(ProElement &e, int v) { e.raw.edit({1, 10}, [&](WireMessage &m) { setNonZeroInt(m, 1, v); m.remove(4); }); }
QList<double> strokeDashes(const ProElement &e)
{
    const double w = qMax(e.strokeWidth(), 0.5);
    QList<double> own;
    double sum = 0;
    if (const auto m = value(e, {1, 10})) for (const auto &v : m->values(4)) if (v.type == WireMessage::Value::Fixed64) { const double d = std::bit_cast<double>(v.number); own.append(d * w); sum += d; }
    if (own.size() > 1 && sum > 0) return own;
    switch (strokeStyle(e)) { case 1: return {w, w}; case 2: return {w * 3, w * 2}; case 3: return {w * 6, w * 3}; default: return {}; }
}
ProFeather feather(const ProElement &e) { const auto m = value(e, {1, 12}).value_or(WireMessage()); return {m.boolean(3), choice<ProFeather::Style>(m.integer(1), 2), m.real(2).value_or(0)}; }
void setFeather(ProElement &e, const ProFeather &v) { e.raw.edit({1, 12}, [&](WireMessage &m) { setNonZeroInt(m, 1, int(v.style)); m.setReal(2, v.radius); m.setBool(3, v.isEnabled); }); }
ProLineBackground lineBackground(const ProElement &e)
{
    const auto m = value(e, {1, 14});
    if (!m) return {};
    return {m->boolean(1), choice<ProLineBackground::Style>(m->integer(4), 2), m->real(5).value_or(0), m->real(2).value_or(0), m->real(6).value_or(0), m->real(3).value_or(0)};
}
void setLineBackground(ProElement &e, const ProLineBackground &v) { e.raw.edit({1, 14}, [&](WireMessage &m) { m.setBool(1, v.isEnabled); setNonZero(m, 2, v.addedHeight); setNonZero(m, 3, v.shiftY); setNonZeroInt(m, 4, int(v.style)); setNonZero(m, 5, v.addedWidth); setNonZero(m, 6, v.shiftX); }); }
ProInsets margins(const ProElement &e) { const auto m = value(e, {1, 13, 8}).value_or(WireMessage()); return {m.real(1).value_or(0), m.real(2).value_or(0), m.real(3).value_or(0), m.real(4).value_or(0)}; }
void setMargins(ProElement &e, const ProInsets &v) { e.raw.edit({1, 13, 8}, [&](WireMessage &m) { setNonZero(m, 1, v.left); setNonZero(m, 2, v.right); setNonZero(m, 3, v.top); setNonZero(m, 4, v.bottom); }); }
QString lineDelimiter(const ProElement &e) { return value(e, {1, 13}).value_or(WireMessage()).string(11).value_or(QStringLiteral(" ")); }
void setLineDelimiter(ProElement &e, const QString &v) { e.raw.edit({1, 13}, [&](WireMessage &m) { m.setString(11, v); }); }
ProScroller scroller(const ProElement &e)
{
    const auto m = e.raw.message(9);
    if (!m) return {};
    return {m->boolean(1), m->real(2).value_or(0), m->boolean(3), m->real(4).value_or(0), choice<ProScroller::Direction>(m->integer(5), 3), m->boolean(6), m->real(7).value_or(0), m->real(8).value_or(0)};
}
void setScroller(ProElement &e, const ProScroller &v)
{
    e.raw.edit({9}, [&](WireMessage &m) { m.setBool(1, v.isEnabled); setNonZero(m, 2, v.rate); m.setBool(3, v.repeats); setNonZero(m, 4, v.gap); setNonZeroInt(m, 5, int(v.direction)); m.setBool(6, v.startsOffScreen); setNonZero(m, 7, v.fadeStart); setNonZero(m, 8, v.fadeEnd); });
}
static std::optional<ProBuild> build(const ProElement &e, int n) { const auto m = e.raw.message(n); return m ? std::optional(ProBuild::from(*m)) : std::nullopt; }
static void setBuild(ProElement &e, int n, const std::optional<ProBuild> &v) { e.raw.setMessage(n, v ? std::optional(v->raw(e.raw.message(n), e.id())) : std::nullopt); }
std::optional<ProBuild> buildIn(const ProElement &e) { return build(e, 2); }
void setBuildIn(ProElement &e, const std::optional<ProBuild> &v) { setBuild(e, 2, v); }
std::optional<ProBuild> buildOut(const ProElement &e) { return build(e, 3); }
void setBuildOut(ProElement &e, const std::optional<ProBuild> &v) { setBuild(e, 3, v); }
static bool isSource(const WireMessage &m) { return !m.fields.isEmpty() && m.fields.first().number != 9; }
std::optional<WireMessage> textLink(const ProElement &e) { for (const auto &l : e.raw.messages(6)) if (isSource(l)) return l; return std::nullopt; }
void setTextLink(ProElement &e, const std::optional<WireMessage> &v)
{
    auto links = e.raw.messages(6);
    const auto i = std::find_if(links.begin(), links.end(), isSource) - links.begin();
    if (i < links.size()) { if (v) links[i] = *v; else links.removeAt(i); } else if (v) links.prepend(*v);
    e.raw.setMessages(6, links);
}
std::optional<QString> linkedTimer(const ProElement &e)
{
    if (!e.raw.has(6)) return std::nullopt;
    const auto l = textLink(e);
    const auto t = l ? l->message(3) : std::nullopt;
    return t ? std::optional(t->string(2).value_or(QString())) : std::nullopt;
}
std::optional<ProVisibility> visibility(const ProElement &e) { for (const auto &l : e.raw.messages(6)) if (l.has(9)) { const auto m = l.message(9); return m ? std::optional(ProVisibility::from(*m)) : std::nullopt; } return std::nullopt; }
void setVisibility(ProElement &e, const std::optional<ProVisibility> &v)
{
    if (v == visibility(e)) return;
    auto links = e.raw.messages(6);
    links.removeIf([](const WireMessage &l) { return l.has(9); });
    if (v) links.append(make([&](WireMessage &l) { l.setMessage(9, v->raw()); }));
    e.raw.setMessages(6, links);
}

// MARK: Slide
QStringList buildOrder(const ProSlide &s) { QStringList o; if (const auto m = s.raw.message(1)) for (const auto &i : m->messages(2)) if (const auto id = i.string(1)) o.append(*id); return o; }
void setBuildOrder(ProSlide &s, const QStringList &v) { QList<WireMessage> all; for (const auto &i : v) all.append(uuidMessage(i)); s.raw.edit({1}, [&](WireMessage &m) { m.setMessages(2, all); }); }
QList<ProGuide> guides(const ProSlide &s) { QList<ProGuide> o; if (const auto m = s.raw.message(1)) for (const auto &g : m->messages(3)) o.append({g.message(1).value_or(WireMessage()).string(1).value_or(QString()), g.integer(2) == 1, g.real(3).value_or(0)}); return o; }
void setGuides(ProSlide &s, const QList<ProGuide> &v)
{
    QList<WireMessage> all;
    for (const auto &g : v) all.append(make([&](WireMessage &m) { m.setMessage(1, uuidMessage(g.id)); setNonZeroInt(m, 2, g.isVertical ? 1 : 0); setNonZero(m, 3, g.position); }));
    s.raw.edit({1}, [&](WireMessage &m) { m.setMessages(3, all); });
}
static std::optional<Transition> stored(const WireMessage &m, int n) { const auto t = m.message(n); return t ? std::optional(transitionFrom(*t)) : std::nullopt; }
static void store(WireMessage &m, int n, const std::optional<Transition> &v) { m.setMessage(n, v ? std::optional(transitionRaw(*v, m.message(n))) : std::nullopt); }
std::optional<Transition> transition(const ProSlide &s) { return stored(s.raw, 5); }
void setTransition(ProSlide &s, const std::optional<Transition> &v) { store(s.raw, 5, v); }
std::optional<Transition> transition(const ProPresentation &p) { return stored(p.raw, 18); }
void setTransition(ProPresentation &p, const std::optional<Transition> &v) { store(p.raw, 18, v); }
QList<ProElement> wordBoxes(const ProSlide &s)
{
    QList<ProElement> o;
    for (const auto &e : s.elements()) if (isTextBox(e) && !e.isHidden() && !e.isLocked() && !textLink(e)) o.append(e);
    std::stable_sort(o.begin(), o.end(), [](const ProElement &a, const ProElement &b) { const auto f = a.frame(), g = b.frame(); return f.y != g.y ? f.y < g.y : f.x < g.x; });
    return o;
}

// MARK: Pictures
static int part(const ProMedia &m) { return m.content() == ProMedia::Content::Image ? 5 : m.content() == ProMedia::Content::Video ? 6 : m.raw.has(7) ? 7 : m.raw.has(8) ? 8 : 5; }
static WireMessage drawing(const ProMedia &m) { return m.raw.at({part(m), 1}).value_or(WireMessage()); }
static void change(ProMedia &m, const std::function<void(WireMessage &)> &f) { m.raw.edit({part(m), 1}, f); }
PictureScaling scaling(const ProMedia &m) { return choice<PictureScaling>(drawing(m).integer(1), 3); }
void setScaling(ProMedia &m, PictureScaling v) { change(m, [&](WireMessage &d) { setNonZeroInt(d, 1, int(v)); }); }
int alignment(const ProMedia &m) { return int(drawing(m).integer(2).value_or(0)); }
void setAlignment(ProMedia &m, int v) { change(m, [&](WireMessage &d) { setNonZeroInt(d, 2, v); }); }
bool flippedHorizontally(const ProMedia &m) { return drawing(m).boolean(3); }
bool flippedVertically(const ProMedia &m) { return drawing(m).boolean(4); }
void setFlipped(ProMedia &m, bool h, bool v) { change(m, [&](WireMessage &d) { d.setBool(3, h); d.setBool(4, v); }); }
bool blursEdges(const ProMedia &m) { return drawing(m).boolean(16); }
void setBlursEdges(ProMedia &m, bool v) { change(m, [&](WireMessage &d) { d.setBool(16, v); }); }
int turns(const ProMedia &m) { return int(drawing(m).integer(10).value_or(0)); }
void setTurns(ProMedia &m, int v) { change(m, [&](WireMessage &d) { setNonZeroInt(d, 10, v); }); }
std::optional<ProInsets> crop(const ProMedia &m)
{
    const auto d = drawing(m);
    const auto i = d.message(14);
    if (!d.boolean(13) || !i) return std::nullopt;
    return ProInsets{i->real(1).value_or(0), i->real(2).value_or(0), i->real(3).value_or(0), i->real(4).value_or(0)};
}
void setCrop(ProMedia &m, const std::optional<ProInsets> &v)
{
    change(m, [&](WireMessage &d) { d.setBool(13, v.has_value()); if (v) d.edit({14}, [&](WireMessage &i) { setNonZero(i, 1, v->left); setNonZero(i, 2, v->right); setNonZero(i, 3, v->top); setNonZero(i, 4, v->bottom); }); });
}

} // namespace amvon
