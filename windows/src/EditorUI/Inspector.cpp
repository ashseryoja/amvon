#include "Inspector.h"
#include "Render/Fields.h"
#include "LetterRows.h"
#include "Themes.h"
#include <QFileInfo>
#include <QGuiApplication>
#include <QSettings>
#include <QTimer>
#include <cmath>
#include <algorithm>

namespace amvon::editor {

using E = ProElement;
static QString s(const char *key) { return QLatin1String(key); }

const QList<ShapeChoice> &readyShapes()
{
    using K = ProShape::Kind;
    const auto make = [](K k, const std::function<void(ProShape &)> &f = {}) { ProShape x; x.kind = k; if (f) f(x); return x; };
    static const QList<ShapeChoice> all{
        {make(K::Rectangle), s("Rectangle"), s("rectangle")}, {make(K::Rounded, [](ProShape &x) { x.radius = 0.2; }), s("Rounded rectangle"), s("rectangle.roundedtop")}, {make(K::Ellipse), s("Ellipse"), s("circle")},
        {make(K::Triangle), s("Triangle"), s("triangle")}, {make(K::RightTriangle), s("Right triangle"), s("righttriangle")}, {make(K::Rhombus), s("Rhombus"), s("diamond")},
        {make(K::Polygon, [](ProShape &x) { x.points = 6; }), s("Polygon"), s("hexagon")}, {make(K::Star, [](ProShape &x) { x.points = 5; x.inner = 0.4; }), s("Star"), s("star")},
        {make(K::Arrow, [](ProShape &x) { x.x = 0.6; x.y = 0.25; }), s("Arrow"), s("arrowshape.right")}, {make(K::DoubleArrow, [](ProShape &x) { x.x = 0.75; x.y = 0.25; }), s("Double arrow"), s("arrowshape.left.arrowshape.right")}};
    return all;
}
QString shapeTitle(const ProShape &x) { for (const auto &c : readyShapes()) if (c.shape.kind == x.kind) return c.title; return s("Own path"); }

Inspector::Inspector(QObject *parent) : PropertySheet(parent), order(new RowList({"number", "title", "isIn", "start", "isSelected"}, this))
{
    addShape(); addText(); addSlide(); addBuilds();
    // A missing file may be there again.
    if (qGuiApp) connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState s) { if (s == Qt::ApplicationActive) refreshSoon(); });
}
void Inspector::setEditor(SlideEditor *v)
{
    if (v == e) return;
    if (e) { e->disconnect(this); e->context->workspace()->timers.disconnect(this); e->context->workspace()->media.disconnect(this); }
    e = v;
    if (e) {
        for (const auto signal : {&SlideEditor::slideChanged, &SlideEditor::typed, &SlideEditor::toolChanged, &SlideEditor::copiedStyleChanged, &SlideEditor::slidesChanged}) connect(e, signal, this, &Inspector::update);
        connect(e, &SlideEditor::selectionChanged, this, [this] { settle(); update(); });
        connect(e, &SlideEditor::typingChanged, this, &Inspector::update);
        connect(&e->context->workspace()->timers, &StoreBase::changed, this, &Inspector::update);
        connect(&e->context->workspace()->media, &StoreBase::changed, this, &Inspector::update);
    }
    emit editorChanged();
    settle();
    setPages({page});
    update();
}
void Inspector::setTab(const QString &v)
{
    if (v == page) return;
    page = v;
    setPages({page});
    emit tabChanged();
    update();
}
/// What was looked at last for an object: Text or Shape.
static const QString lastTab = QStringLiteral("editor/objectTab");
void Inspector::choose(const QString &v)
{
    if (v == u"text" || v == u"shape") QSettings().setValue(lastTab, v);
    setTab(v);
}
void Inspector::settle()
{
    if (!e) return;
    const auto l = e->selected();
    const bool words = std::any_of(l.begin(), l.end(), isTextBox);
    if (l.isEmpty()) { if (page == u"text" || page == u"shape") setTab(s("slide")); }
    else if (page == u"slide") setTab(words && QSettings().value(lastTab).toString() != u"shape" ? s("text") : s("shape"));
    else if (page == u"text" && !words) setTab(s("shape"));
}
void Inspector::update()
{
    refreshSoon();
    if (!e || page != u"build") { if (order->count() && page != u"build") order->setRows({}); return; }
    QList<RowList::Row> rows;
    int n = 0;
    for (const auto &x : builds::steps(e->slide())) rows.append({x.id, {++n, titleOf(x.element), x.isIn, int(x.build.start), e->selection().contains(x.element.id())}});
    order->setRows(rows);
}
void Inspector::align(const QString &side)
{
    static const QHash<QString, SlideEditor::Side> all{{s("left"), SlideEditor::Side::Left}, {s("centerX"), SlideEditor::Side::CenterX}, {s("right"), SlideEditor::Side::Right}, {s("top"), SlideEditor::Side::Top}, {s("centerY"), SlideEditor::Side::CenterY}, {s("bottom"), SlideEditor::Side::Bottom}};
    if (e && all.contains(side)) { e->align(all.value(side)); e->commit(); }
}
void Inspector::arrange(const QString &order)
{
    static const QHash<QString, SlideEditor::Order> all{{s("front"), SlideEditor::Order::Front}, {s("forward"), SlideEditor::Order::Forward}, {s("backward"), SlideEditor::Order::Backward}, {s("back"), SlideEditor::Order::Back}};
    if (e && all.contains(order)) { e->arrange(all.value(order)); e->commit(); }
}

// MARK: Shape
static QString fillKind(const E &x)
{
    if (x.fillMedia()) return s("media");
    if (fillGradient(x)) return s("gradient");
    const auto f = x.raw.at({1, 9});
    return x.fillColor() || !f || !f->has(5) ? s("color") : s("other");
}
static const ProColor fresh(0.18, 0.44, 0.60);

void Inspector::addShape()
{
    const auto put = [this](const char *key, Get get, Set set = {}) { add(s("shape"), s(key), std::move(get), std::move(set)); };
    const auto selected = [this] { return e ? e->selected() : QList<E>(); };
    const auto one = [this](auto get) { return [this, get]() -> QVariant { if (!e) return {}; const auto l = e->selected(); return l.size() == 1 ? toVariant(get(l.first())) : QVariant(); }; };
    const auto all = [this](auto get) { return [this, get]() -> QVariant { return e ? shown(common(e->selected(), get)) : QVariant(); }; };
    const auto edit = [this](const char *name, auto f, bool locked = false) { return [this, name, f, locked](const QVariant &v) { if (e) e->applySelected(s(name), [&](E &x) { f(x, v); }, locked); }; };

    add({}, s("count"), [selected] { return int(selected().size()); });
    add({}, s("hasSlide"), [this] { return e && e->hasSlide(); });
    const auto every = [selected](auto f) { return [selected, f]() -> QVariant { const auto l = selected(); return !l.isEmpty() && std::all_of(l.begin(), l.end(), f); }; };
    const auto turn = [this](const char *on, const char *off, auto f) { return [this, on, off, f](const QVariant &v) { if (e) e->applySelected(s(v.toBool() ? on : off), [&](E &x) { f(x, v.toBool()); }, true); }; };
    add({}, s("allLocked"), every([](const E &x) { return x.isLocked(); }));
    put("name", one([](const E &x) { return x.name(); }), edit("Rename object", [](E &x, const QVariant &v) { x.setName(v.toString()); }, true));
    put("locked", every([](const E &x) { return x.isLocked(); }), turn("Lock", "Unlock", [](E &x, bool on) { x.setLocked(on); }));
    put("hidden", every([](const E &x) { return x.isHidden(); }), turn("Hide", "Show", [](E &x, bool on) { x.setHidden(on); }));

    // Place
    const auto frame = [edit](const char *name, auto f) { return edit(name, [f](E &x, const QVariant &v) { ProRect r = x.frame(); f(r, x, v.toDouble()); place(x, r); editor::settle(x); }); };
    put("x", all([](const E &x) { return x.frame().x; }), frame("Move", [](ProRect &r, const E &, double v) { r.x = v; }));
    put("y", all([](const E &x) { return x.frame().y; }), frame("Move", [](ProRect &r, const E &, double v) { r.y = v; }));
    put("w", all([](const E &x) { return x.frame().width; }), frame("Resize", [](ProRect &r, const E &x, double v) { if (isAspectLocked(x) && r.width > 0) r.height *= v / r.width; r.width = v; }));
    put("h", all([](const E &x) { return x.frame().height; }), frame("Resize", [](ProRect &r, const E &x, double v) { if (isAspectLocked(x) && r.height > 0) r.width *= v / r.height; r.height = v; }));
    put("angle", all([](const E &x) { return x.rotation(); }), edit("Rotate", [](E &x, const QVariant &v) { x.setRotation(degrees(v.toDouble())); }));
    put("mirrorX", all([](const E &x) { return flippedHorizontally(x); }), edit("Mirror", [](E &x, const QVariant &) { setFlipped(x, !flippedHorizontally(x), flippedVertically(x)); }));
    put("mirrorY", all([](const E &x) { return flippedVertically(x); }), edit("Mirror", [](E &x, const QVariant &) { setFlipped(x, flippedHorizontally(x), !flippedVertically(x)); }));
    put("keeps", all([](const E &x) { return isAspectLocked(x); }), edit("Keep proportions", [](E &x, const QVariant &v) { setAspectLocked(x, v.toBool()); }));
    put("opacity", all([](const E &x) { return x.opacity(); }), edit("Opacity", [](E &x, const QVariant &v) { x.setOpacity(std::round(v.toDouble() * 100) / 100); }));

    // Fill
    put("fillOn", [selected] { return common(selected(), [](const E &x) { return x.fillEnabled(); }).value_or(true); }, edit("Fill", [](E &x, const QVariant &v) { x.setFillEnabled(v.toBool()); if (v.toBool() && fillKind(x) == u"color" && !x.fillColor()) fillWith(x, fresh); }));
    put("fillKind", all([](const E &x) { return fillKind(x); }), [this](const QVariant &v) {
        if (!e) return;
        if (v.toString() == u"color") e->applySelected(s("Fill colour"), [](E &x) { const auto g = fillGradient(x); fillWith(x, g && !g->stops.isEmpty() ? g->stops.first().color : fresh); });
        else if (v.toString() == u"gradient") e->applySelected(s("Fill gradient"), [](E &x) { const ProColor c = x.fillColor().value_or(ProColor(0.16, 0.45, 0.62)); ProGradient g; g.stops = {{c, 0}, {ProColor(c.r * 0.35, c.g * 0.35, c.b * 0.45, c.a), 1}}; setFillGradient(x, g); });
    });
    put("fillColor", [selected]() -> QVariant { const auto c = common(selected(), [](const E &x) { return x.fillColor(); }); return c ? toVariant(*c) : QVariant(); }, edit("Fill colour", [](E &x, const QVariant &v) { fillWith(x, colorFrom(v)); }));
    put("fillGradient", [selected]() -> QVariant { const auto l = selected(); const auto g = l.isEmpty() ? std::nullopt : fillGradient(l.first()); return g ? QVariant(toMap(*g)) : QVariant(); }, [this](const QVariant &v) {
        const auto l = e ? e->selected() : QList<E>();
        auto g = l.isEmpty() ? std::nullopt : fillGradient(l.first());
        if (!g) return;
        change(*g, v.toMap());
        e->applySelected(s("Fill gradient"), [&](E &x) { setFillGradient(x, g); });
    });

    // A picture or video in it
    const auto media = [selected] { const auto l = selected(); return l.isEmpty() ? std::nullopt : l.first().fillMedia(); };
    const auto inMedia = [edit](const char *name, auto f) { return edit(name, [f](E &x, const QVariant &v) { if (auto m = x.fillMedia()) { f(*m, v); fillWith(x, *m); } }); };
    put("media", [this, media]() -> QVariant {
        const auto m = media();
        if (!m) return {};
        const auto file = e->context->resolve(*m);
        const QString name = m->url() ? m->url()->fileName() : s("No file");
        // A small slide with nothing but the picture, drawn like any other.
        ProSlide picture(ProSize(320, 200));
        ProElement x(name, {0, 0, 320, 200});
        auto plain = *m;
        setScaling(plain, PictureScaling::Fill);
        x.setFillEnabled(true); fillWith(x, plain);
        picture.setElements({x});
        return QVariantMap{{s("name"), name}, {s("path"), file.value_or(QString())}, {s("missing"), !file}, {s("isVideo"), m->content() == ProMedia::Content::Video}, {s("picture"), QVariant::fromValue(picture)}};
    });
    put("mediaScaling", [media]() -> QVariant { const auto m = media(); return m ? QVariant(int(scaling(*m))) : QVariant(); }, inMedia("Media scaling", [](ProMedia &m, const QVariant &v) { setScaling(m, PictureScaling(v.toInt())); }));
    put("mediaAlignment", [media]() -> QVariant { const auto m = media(); return m ? QVariant(alignment(*m)) : QVariant(); }, inMedia("Media alignment", [](ProMedia &m, const QVariant &v) { setAlignment(m, v.toInt()); }));
    put("mediaBlurs", [media] { const auto m = media(); return m && blursEdges(*m); }, inMedia("Blurred edges", [](ProMedia &m, const QVariant &v) { setBlursEdges(m, v.toBool()); }));
    put("mediaMirrorX", [media] { const auto m = media(); return m && flippedHorizontally(*m); }, inMedia("Mirror picture", [](ProMedia &m, const QVariant &) { setFlipped(m, !flippedHorizontally(m), flippedVertically(m)); }));
    put("mediaMirrorY", [media] { const auto m = media(); return m && flippedVertically(*m); }, inMedia("Mirror picture", [](ProMedia &m, const QVariant &) { setFlipped(m, flippedHorizontally(m), !flippedVertically(m)); }));
    put("mediaCrops", [media] { const auto m = media(); return m && crop(*m); }, inMedia("Crop", [](ProMedia &m, const QVariant &v) { setCrop(m, v.toBool() ? std::optional(ProInsets()) : std::nullopt); }));
    const std::pair<const char *, double ProInsets::*> sides[]{{"cropLeft", &ProInsets::left}, {"cropRight", &ProInsets::right}, {"cropTop", &ProInsets::top}, {"cropBottom", &ProInsets::bottom}};
    for (const auto &[key, side] : sides) put(key, [media, side = side]() -> QVariant { const auto m = media(); const auto c = m ? crop(*m) : std::nullopt; return c ? QVariant((*c).*side) : QVariant(); }, inMedia("Crop", [side = side](ProMedia &m, const QVariant &v) { auto c = crop(m).value_or(ProInsets()); c.*side = v.toDouble(); setCrop(m, c); }));

    // Outline and shadow
    put("outlineOn", [selected] { return common(selected(), [](const E &x) { return x.strokeEnabled(); }).value_or(true); }, edit("Outline", [](E &x, const QVariant &v) { x.setStrokeEnabled(v.toBool()); if (v.toBool() && x.strokeWidth() == 0) x.setStrokeWidth(3); }));
    put("outlineColor", all([](const E &x) { return x.strokeColor(); }), edit("Outline colour", [](E &x, const QVariant &v) { x.setStrokeColor(colorFrom(v)); }));
    put("outlineWidth", all([](const E &x) { return x.strokeWidth(); }), edit("Outline width", [](E &x, const QVariant &v) { x.setStrokeWidth(v.toDouble()); }));
    put("outlineStyle", all([](const E &x) { return strokeStyle(x); }), edit("Outline style", [](E &x, const QVariant &v) { setStrokeStyle(x, v.toInt()); }));
    put("shadowOn", [selected] { return common(selected(), [](const E &x) { return x.shadowEnabled(); }).value_or(true); }, edit("Shadow", [](E &x, const QVariant &v) { if (v.toBool() && x.shadow().opacity == 0) x.setShadow(ProShadow()); x.setShadowEnabled(v.toBool()); }));
    put("shadow", [selected]() -> QVariant { const auto l = selected(); return toMap(l.isEmpty() ? ProShadow() : l.first().shadow()); }, [this](const QVariant &v) {
        const auto l = e ? e->selected() : QList<E>();
        if (l.isEmpty()) return;
        ProShadow now = l.first().shadow();
        change(now, v.toMap());
        e->applySelected(s("Shadow"), [&](E &x) { x.setShadow(now); });
    });

    // Shape
    const auto shapes = [selected] { return common(selected(), [](const E &x) { return shape(x); }); };
    put("shape", [shapes]() -> QVariant { const auto x = shapes(); return x ? QVariant(int(x->kind)) : QVariant(); }, [this](const QVariant &v) {
        const auto *c = [&]() -> const ShapeChoice * { for (const auto &x : readyShapes()) if (x.title == v.toString()) return &x; return nullptr; }();
        if (e && c) e->applySelected(s("Shape"), [&](E &x) { setShape(x, c->shape); });
    });
    put("shapeTitle", [shapes]() -> QVariant { const auto x = shapes(); return x ? shapeTitle(*x) : QVariant(); });
    const auto part = [&](const char *key, const char *name, auto get, auto set) {
        put(key, [shapes, get]() -> QVariant { const auto x = shapes(); return x ? QVariant(get(*x)) : QVariant(); }, [this, shapes, name, set](const QVariant &v) { auto x = shapes(); if (!x || !e) return; set(*x, v.toDouble()); e->applySelected(s(name), [&](E &y) { setShape(y, *x); }); });
    };
    part("corners", "Corner radius", [](const ProShape &x) { return x.radius * 2; }, [](ProShape &x, double v) { x.radius = std::round(v * 50) / 100; });
    part("sides", "Sides", [](const ProShape &x) { return x.points; }, [](ProShape &x, double v) { x.points = int(v); });
    part("points", "Star", [](const ProShape &x) { return x.points; }, [](ProShape &x, double v) { x.points = int(v); });
    part("depth", "Star", [](const ProShape &x) { return 1 - x.inner; }, [](ProShape &x, double v) { x.inner = 1 - v; });
    part("head", "Arrow", [](const ProShape &x) { return 1 - x.x; }, [](ProShape &x, double v) { x.x = 1 - v; });
    part("shaft", "Arrow", [](const ProShape &x) { return 1 - 2 * x.y; }, [](ProShape &x, double v) { x.y = (1 - v) / 2; });
    put("closed", one([](const E &x) { return isPathClosed(x); }), edit("Close path", [](E &x, const QVariant &v) { setPath(x, x.path(), v.toBool()); }));
    put("editsPoints", [this] { return e && e->tool() == SlideEditor::Tool::Points; }, [this](const QVariant &v) { if (!e) return; const auto l = e->selected(); if (v.toBool() && l.size() == 1) e->setTool(SlideEditor::Tool::Points, l.first().id()); else e->setTool(SlideEditor::Tool::Select); });

    // Soft edge
    const auto soft = [edit](auto f) { return edit("Soft edge", [f](E &x, const QVariant &v) { auto y = feather(x); f(y, v); setFeather(x, y); }); };
    put("softSummary", [selected] { const auto l = selected(); return std::any_of(l.begin(), l.end(), [](const E &x) { return feather(x).isEnabled; }) ? s("On") : s("Off"); });
    put("softOn", [selected] { return common(selected(), [](const E &x) { return feather(x).isEnabled; }).value_or(true); }, soft([](ProFeather &f, const QVariant &v) { f.isEnabled = v.toBool(); if (f.isEnabled && f.radius <= 0.05) f.radius = 0.2; }));
    put("softStyle", all([](const E &x) { return feather(x).style; }), soft([](ProFeather &f, const QVariant &v) { f.style = ProFeather::Style(v.toInt()); }));
    put("softness", [selected]() -> QVariant { const auto l = selected(); return l.isEmpty() ? 0.0 : feather(l.first()).radius; }, soft([](ProFeather &f, const QVariant &v) { f.radius = std::round(v.toDouble() * 100) / 100; }));

    // Visibility
    using V = ProVisibility;
    using C = V::Condition;
    const auto conditions = [this](auto f) { return [this, f](const QVariant &v) {
        if (!e) return;
        const auto l = e->selected();
        e->applySelected(s("Visibility"), [&](E &x) { V y = visibility(x).value_or(V()); f(y, v.toMap(), v); setVisibility(x, y.conditions.isEmpty() ? std::nullopt : std::optional(y)); });
    }; };
    put("visibilitySummary", [selected] { const auto l = selected(); return std::all_of(l.begin(), l.end(), [](const E &x) { return !visibility(x); }) ? s("Always") : s("With conditions"); });
    put("conditionMode", [selected]() -> QVariant { const auto l = selected(); const auto v = l.isEmpty() ? std::nullopt : visibility(l.first()); return v ? QVariant(int(v->mode)) : QVariant(); }, conditions([](V &y, const QVariantMap &, const QVariant &v) { y.mode = V::Mode(v.toInt()); }));
    // [{kind, id, name, on, playing, index}]
    put("conditions", [this, selected]() -> QVariant {
        QVariantList out;
        const auto l = selected();
        const auto v = l.isEmpty() ? std::nullopt : visibility(l.first());
        if (!v) return out;
        for (const auto &c : v->conditions) {
            QVariantMap m{{s("kind"), int(c.kind)}, {s("id"), c.id}, {s("on"), c.on}, {s("playing"), int(c.playing)}, {s("index"), c.index}};
            if (c.kind == C::Kind::Element || c.kind == C::Kind::Timer) {
                QString now;
                if (c.kind == C::Kind::Element) { for (const auto &x : e->elements()) if (sameID(x.id(), c.id)) now = titleOf(x); }
                else for (const auto &t : e->context->workspace()->timers.items()) if (sameID(t.id.toString(QUuid::WithoutBraces), c.id) || t.name == c.name) { now = t.name; break; }
                m.insert(s("name"), now.isEmpty() ? c.name + s(" (not found)") : now);
            }
            out.append(m);
        }
        return out;
    }, conditions([](V &y, const QVariantMap &m, const QVariant &) {
        // {add: kind, id, name} · {row, remove} · {row, id, name} · {row, on} · {row, playing} · {row, index}
        if (m.contains(s("add"))) { C c; c.kind = C::Kind(m.value(s("add")).toInt()); c.id = m.value(s("id")).toString(); c.name = m.value(s("name")).toString(); if (c.kind == C::Kind::Video || c.kind == C::Kind::Audio) c.playing = V::Playing::IsRunning; y.conditions.append(c); return; }
        const int i = m.value(s("row")).toInt();
        if (i < 0 || i >= y.conditions.size()) return;
        if (m.contains(s("remove"))) { y.conditions.removeAt(i); return; }
        auto &c = y.conditions[i];
        if (m.contains(s("id"))) { c.id = m.value(s("id")).toString(); c.name = m.value(s("name")).toString(); }
        if (m.contains(s("on"))) c.on = m.value(s("on")).toBool();
        if (m.contains(s("playing"))) c.playing = V::Playing(m.value(s("playing")).toInt());
        if (m.contains(s("index"))) c.index = m.value(s("index")).toInt();
    }));
}
void Inspector::putMedia(const QString &path)
{
    if (!e) return;
    const auto fresh = SlideEditor::objectFor(path, e->context, e->slide(), {}, std::nullopt, false);
    const auto m = fresh ? fresh->fillMedia() : std::nullopt;
    if (!m) return;
    e->applySelected(s("Media"), [&](E &x) {
        ProMedia n = *m;
        if (const auto old = x.fillMedia()) { setScaling(n, scaling(*old)); setAlignment(n, alignment(*old)); setBlursEdges(n, blursEdges(*old)); } else setScaling(n, PictureScaling::Fill);
        x.setFillEnabled(true);
        fillWith(x, n);
    });
    e->commit();
}

void Inspector::putFile(const QUrl &file) { if (file.isLocalFile()) putMedia(file.toLocalFile()); }

// MARK: Text
void Inspector::addText()
{
    const auto put = [this](const char *key, Get get, Set set = {}) { add(s("text"), s(key), std::move(get), std::move(set)); };
    const auto selected = [this] { return e ? e->selected() : QList<E>(); };
    const auto all = [this](auto get) { return [this, get]() -> QVariant { return e ? shown(common(e->selected(), get)) : QVariant(); }; };
    const auto edit = [this](const char *name, auto f) { return [this, name, f](const QVariant &v) { if (e) e->applySelected(s(name), [&](E &x) { f(x, v); }); }; };
    StyleTarget t;
    t.styles = [this] { return e ? e->styles() : QList<TextStyle>(); };
    t.style = [this](const QString &name, const Styling &f, bool paragraphs) { if (e) e->style(name, f, paragraphs); };
    t.boxes = [selected] { auto l = selected(); l.removeIf([](const E &x) { return !isTextBox(x) && !x.rtf(); }); return l; };
    t.change = [this](const QString &name, const std::function<void(E &)> &f) { if (e) e->applySelected(name, f); };
    t.fit = [this](const std::function<void(TextFit &)> &f) { if (e) e->fit(f); };
    addLetterRows([this](const QString &key, std::function<QVariant()> get, std::function<void(const QVariant &)> set) { add(s("text"), key, std::move(get), std::move(set)); }, t);

    put("isPart", [this] { return e && e->typing() && e->typing()->isPart(); });
    put("grows", [selected] { return common(selected(), [](const E &x) { return x.textScaling(); }) == E::Scaling::Container; }, edit("Text fit", [](E &x, const QVariant &v) { x.setTextScaling(v.toBool() ? E::Scaling::Container : E::Scaling::None); editor::settle(x); }));
    put("canPasteStyle", [] { return SlideEditor::copiedStyle.has_value(); });

    // Margins
    const std::pair<const char *, double ProInsets::*> sides[]{{"marginLeft", &ProInsets::left}, {"marginRight", &ProInsets::right}, {"marginTop", &ProInsets::top}, {"marginBottom", &ProInsets::bottom}};
    for (const auto &[key, side] : sides) put(key, all([side = side](const E &x) { return margins(x).*side; }), edit("Margins", [side = side](E &x, const QVariant &v) { auto m = margins(x); m.*side = v.toDouble(); setMargins(x, m); editor::settle(x); }));
    put("spacingSummary", [t, selected] {
        const auto l = t.styles(); const auto b = selected();
        const bool own = std::any_of(l.begin(), l.end(), [](const TextStyle &x) { const auto &p = x.paragraph; return (p.lineHeightMultiple != 0 && p.lineHeightMultiple != 1) || p.lineSpacing != 0 || p.spacing != 0 || x.character.kern != 0; })
            || std::any_of(b.begin(), b.end(), [](const E &x) { return margins(x) != ProInsets(); });
        return own ? s("Changed") : s("Standard");
    });

    // Lines
    put("lineSummary", [t, selected] {
        QStringList out;
        const auto l = selected(); const auto y = t.styles();
        if (std::any_of(l.begin(), l.end(), [](const E &x) { return lineBackground(x).isEnabled; })) out.append(s("Bar"));
        if (std::any_of(y.begin(), y.end(), [](const TextStyle &x) { return x.paragraph.list.has_value(); })) out.append(s("List"));
        if (std::any_of(l.begin(), l.end(), [](const E &x) { return x.lineTransform() != E::LineTransform::None; })) out.append(s("Own breaks"));
        return out.isEmpty() ? s("As typed") : out.join(s(", "));
    });
    put("lineBreaks", all([](const E &x) { return x.lineTransform(); }), edit("Line breaks", [](E &x, const QVariant &v) {
        const auto k = E::LineTransform(v.toInt());
        x.setLineTransform(k);
        const auto m = x.raw.at({1, 13});
        if (k == E::LineTransform::ReplaceReturns && !(m && m->has(11))) setLineDelimiter(x, QStringLiteral("  •  "));
    }));
    put("lineDelimiter", all([](const E &x) { return lineDelimiter(x); }), edit("Line separator", [](E &x, const QVariant &v) { setLineDelimiter(x, v.toString()); }));
    const auto bar = [edit](const char *name, auto f) { return edit(name, [f](E &x, const QVariant &v) { auto l = lineBackground(x); f(l, v); setLineBackground(x, l); }); };
    put("barOn", [selected] { return common(selected(), [](const E &x) { return lineBackground(x).isEnabled; }).value_or(true); }, edit("Bar behind the lines", [](E &x, const QVariant &v) {
        auto l = lineBackground(x);
        l.isEnabled = v.toBool();
        setLineBackground(x, l);
        if (l.isEnabled && !x.fillEnabled()) { x.setFillEnabled(true); fillWith(x, ProColor(0, 0, 0, 0.6)); }
    }));
    put("barColor", [selected]() -> QVariant { const auto l = selected(); return l.isEmpty() ? QVariant() : toVariant(l.first().fillColor()); }, edit("Bar colour", [](E &x, const QVariant &v) { x.setFillEnabled(true); fillWith(x, colorFrom(v)); }));
    put("barStyle", [selected]() -> QVariant { const auto l = selected(); return l.isEmpty() ? QVariant() : QVariant(int(lineBackground(l.first()).style)); }, bar("Bar width", [](ProLineBackground &l, const QVariant &v) { l.style = ProLineBackground::Style(v.toInt()); }));
    const std::pair<const char *, double ProLineBackground::*> parts[]{{"barWider", &ProLineBackground::addedWidth}, {"barTaller", &ProLineBackground::addedHeight}, {"barX", &ProLineBackground::shiftX}, {"barY", &ProLineBackground::shiftY}};
    for (const auto &[key, member] : parts) put(key, all([member = member](const E &x) { return lineBackground(x).*member; }), bar("Bar behind the lines", [member = member](ProLineBackground &l, const QVariant &v) { l.*member = v.toDouble(); }));

    // List: {kind, before, after, start}
    put("list", [t]() -> QVariant {
        for (const auto &x : t.styles()) if (x.paragraph.list) { const auto m = letters::marker(*x.paragraph.list); return QVariantMap{{s("kind"), m.kind}, {s("before"), m.before}, {s("after"), m.after}, {s("start"), qMax(1, x.paragraph.list->start)}}; }
        return {};
    }, [this, t](const QVariant &v) {
        if (!e) return;
        if (v.typeId() == QMetaType::Bool) { const auto f = v.toBool() ? std::optional(letters::format({4, {}, {}})) : std::nullopt; e->style(s("List"), [f](TextStyle &x) { letters::setList(x, f); }, true); return; }
        const auto m = v.toMap();
        letters::Marker now{4, {}, {}};
        int start = 1;
        for (const auto &x : t.styles()) if (x.paragraph.list) { now = letters::marker(*x.paragraph.list); start = qMax(1, x.paragraph.list->start); break; }
        if (m.contains(s("kind"))) {
            // Numbers get a full stop, signs stand alone.
            const int k = m.value(s("kind")).toInt();
            if (k <= 6) { now.before.clear(); now.after.clear(); } else if (now.kind <= 6) { now.before.clear(); now.after = s("."); }
            now.kind = k;
        }
        if (m.contains(s("before"))) now.before = m.value(s("before")).toString();
        if (m.contains(s("after"))) now.after = m.value(s("after")).toString();
        if (m.contains(s("start"))) start = m.value(s("start")).toInt();
        if (now.kind < 0) return;
        e->style(s("List"), [f = letters::format(now), start](TextStyle &x) { letters::setList(x, f, start); }, true);
    });

    // Scrolling
    const auto scroll = [edit](auto f) { return edit("Scrolling", [f](E &x, const QVariant &v) { auto y = scroller(x); f(y, v); setScroller(x, y); }); };
    const auto first = [selected](auto get) { return [selected, get]() -> QVariant { const auto l = selected(); return l.isEmpty() ? QVariant() : toVariant(get(scroller(l.first()))); }; };
    put("scrollSummary", [selected] { const auto l = selected(); return std::any_of(l.begin(), l.end(), [](const E &x) { return scroller(x).isEnabled; }) ? s("On") : s("Off"); });
    put("scrollOn", [selected] { return common(selected(), [](const E &x) { return scroller(x).isEnabled; }).value_or(true); }, scroll([](ProScroller &y, const QVariant &v) { y.isEnabled = v.toBool(); if (y.isEnabled && y.rate == 0) y.rate = 0.5; }));
    put("scrollDirection", first([](const ProScroller &y) { return y.direction; }), scroll([](ProScroller &y, const QVariant &v) { y.direction = ProScroller::Direction(v.toInt()); }));
    put("scrollRate", first([](const ProScroller &y) { return y.rate; }), scroll([](ProScroller &y, const QVariant &v) { y.rate = std::round(v.toDouble() * 100) / 100; }));
    put("scrollRepeats", first([](const ProScroller &y) { return y.repeats; }), scroll([](ProScroller &y, const QVariant &v) { y.repeats = v.toBool(); }));
    put("scrollGap", first([](const ProScroller &y) { return y.gap; }), scroll([](ProScroller &y, const QVariant &v) { y.gap = v.toDouble(); }));
    put("scrollOutside", first([](const ProScroller &y) { return y.startsOffScreen; }), scroll([](ProScroller &y, const QVariant &v) { y.startsOffScreen = v.toBool(); }));
    put("scrollFadeIn", first([](const ProScroller &y) { return y.fadeStart; }), scroll([](ProScroller &y, const QVariant &v) { y.fadeStart = v.toDouble(); }));
    put("scrollFadeOut", first([](const ProScroller &y) { return y.fadeEnd; }), scroll([](ProScroller &y, const QVariant &v) { y.fadeEnd = v.toDouble(); }));

    // Live text
    const auto links = [selected] { return common(selected(), [](const E &x) { return textLink(x); }); };
    put("linkSummary", [selected] {
        QSet<QString> names;
        for (const auto &x : selected()) { const auto k = links::kind(x); names.insert(!textLink(x) ? s("Off") : k ? links::title(*k) : s("Unknown source")); }
        return names.size() > 1 ? s("Several") : names.isEmpty() ? s("Off") : *names.constBegin();
    });
    // {kind (−1 unknown), title, target, targetMissing, date, time, is24}
    put("link", [this, links]() -> QVariant {
        const auto l = links();
        if (!l || !*l) return {};
        const auto k = links::kind(**l);
        QVariantMap m{{s("kind"), k ? int(*k) : -1}, {s("title"), k ? links::title(*k) : s("Source this app does not know")}};
        if (k == LinkKind::Timer || k == LinkKind::Element) {
            const auto r = (*l)->message(k == LinkKind::Timer ? 3 : 2).value_or(WireMessage());
            const QString id = r.message(1).value_or(WireMessage()).string(1).value_or(QString()), name = r.string(2).value_or(QString());
            QString now;
            if (k == LinkKind::Element) { for (const auto &x : e->elements()) if (sameID(x.id(), id)) now = titleOf(x); }
            else for (const auto &t : e->context->workspace()->timers.items()) if (sameID(t.id.toString(QUuid::WithoutBraces), id) || t.name == name) { now = t.name; break; }
            m.insert(s("target"), !now.isEmpty() ? now : name.isEmpty() ? s("Choose…") : name + s(" (not found)"));
        }
        if (k == LinkKind::Clock) { const auto f = (*l)->at({4, 5}).value_or(WireMessage()); m.insert(s("date"), int(f.integer(2).value_or(0))); m.insert(s("time"), int(f.integer(3).value_or(0))); m.insert(s("is24"), f.boolean(4)); }
        return m;
    }, [this](const QVariant &v) {
        // {kind, id, name} · {date} · {time} · {is24}
        if (!e) return;
        const auto m = v.toMap();
        e->endTyping();
        if (m.contains(s("kind"))) {
            const int k = m.value(s("kind")).toInt();
            e->applySelected(s("Live text"), [&](E &x) {
                const auto was = links::kind(x);
                if (k < 0) { setTextLink(x, std::nullopt); return; }
                const auto kind = LinkKind(k);
                std::optional<ProReference> target;
                if (m.contains(s("id"))) target = ProReference(m.value(s("id")).toString(), m.value(s("name")).toString());
                setTextLink(x, links::make(kind, target));
                // A placeholder, so the box can be seen and styled; words of the user's own stay.
                const auto old = RichText::styled(x);
                if (old.isEmpty() || (was && old.text == links::sample(*was))) RichText(kind == LinkKind::Element && target ? target->name : links::sample(kind), RichText::baseStyle(x)).store(x);
            });
            return;
        }
        e->applySelected(s("Live text"), [&](E &x) {
            auto l = textLink(x);
            if (!l) return;
            l->edit({4, 5}, [&](WireMessage &f) {
                const auto put = [&](const char *key, int n) { if (m.contains(s(key))) { const int i = m.value(s(key)).toInt(); f.setInt(n, i == 0 ? std::nullopt : std::optional<qint64>(i)); } };
                put("date", 2); put("time", 3); put("is24", 4);
            });
            setTextLink(x, l);
        });
    });
}

// MARK: Slide
static QVariantMap toMap(const Transition &t, bool isInherited) { auto m = transitions::map(t); m.insert(s("inherited"), isInherited); return m; }
struct SlideSize { ProSize size; const char *title; };
static const QList<SlideSize> &sizes()
{
    static const QList<SlideSize> all{{{1920, 1080}, "HD"}, {{3840, 2160}, "4K"}, {{1280, 720}, "HD 720"}, {{1920, 1200}, "16 : 10"}, {{1024, 768}, "4 : 3"}, {{1080, 1920}, "Upright"}, {{1080, 1080}, "Square"}};
    return all;
}
void Inspector::addSlide()
{
    const auto put = [this](const char *key, Get get, Set set = {}) { add(s("slide"), s(key), std::move(get), std::move(set)); };
    const auto document = [this]() -> PresentationDocument * { return e ? e->host->document() : nullptr; };
    const auto slide = [this] { return e ? e->slide() : ProSlide(); };
    const auto cut = Transition{Transition::Kind::Cut, 0};
    put("isPresentation", [document] { return document() != nullptr; });
    put("slides", [document] { const auto *d = document(); return d ? int(d->content().cues.size()) : 1; });
    put("backgroundOn", [slide] { return slide().drawsBackground(); }, [this](const QVariant &v) { if (e) e->apply(s("Background"), [&](ProSlide &x) { x.setDrawsBackground(v.toBool()); }); });
    put("background", [slide] { return toVariant(slide().background()); }, [this](const QVariant &v) { if (e) e->apply(s("Background colour"), [&](ProSlide &x) { x.setBackground(colorFrom(v)); }); });
    put("backgroundEverywhere", {}, [this, document](const QVariant &) {
        auto *d = document();
        if (!d) return;
        e->flush();
        const bool on = e->slide().drawsBackground(); const auto c = e->slide().background();
        d->edit(s("Background of all slides"), [&](ProPresentation &p) { slidetools::eachSlide(p, [&](ProSlide &x) { x.setDrawsBackground(on); x.setBackground(c); }); });
    });
    put("transition", [document, slide, cut]() -> QVariant { const auto *d = document(); if (!d) return {}; const auto own = transition(slide()); return toMap(own ? *own : transition(d->content()).value_or(cut), !own); }, [this, document, slide, cut](const QVariant &v) {
        auto *d = document();
        if (!d) return;
        const auto m = v.toMap();
        const auto t = m.contains(s("inherit")) ? std::nullopt : std::optional(transitions::read(m, transition(slide()).value_or(transition(d->content()).value_or(cut))));
        e->apply(s("Slide transition"), [&](ProSlide &x) { setTransition(x, t); });
    });
    put("defaultTransition", [document, cut]() -> QVariant { const auto *d = document(); if (!d) return {}; const auto own = transition(d->content()); return toMap(own.value_or(cut), !own); }, [this, document, cut](const QVariant &v) {
        auto *d = document();
        if (!d) return;
        const auto m = v.toMap();
        const auto t = m.contains(s("inherit")) ? std::nullopt : std::optional(transitions::read(m, transition(d->content()).value_or(cut)));
        e->flush();
        d->edit(s("Presentation transition"), [&](ProPresentation &p) { setTransition(p, t); });
    });
    put("notes", [slide] { const auto n = slide().notesRTF(); return n ? RichText::parse(*n).text : QString(); });
    put("slideID", [this] { return e ? e->slideID() : QString(); });
    put("width", [slide] { return slide().size().width; }, [this, slide](const QVariant &v) { resizeSlides({v.toDouble(), slide().size().height}); });
    put("height", [slide] { return slide().size().height; }, [this, slide](const QVariant &v) { resizeSlides({slide().size().width, v.toDouble()}); });
    put("sizeTitle", [slide] { const auto z = slide().size(); for (const auto &x : sizes()) if (x.size == z) return s(x.title); return QStringLiteral("%1 × %2").arg(int(z.width)).arg(int(z.height)); });
    put("isOwnSize", [slide] { const auto z = slide().size(); return std::none_of(sizes().begin(), sizes().end(), [&](const SlideSize &x) { return x.size == z; }); });
    put("size", {}, [this](const QVariant &v) { const int i = v.toInt(); if (i >= 0 && i < sizes().size()) resizeSlides(sizes()[i].size); });
    put("scales", [this] { return scales; }, [this](const QVariant &v) { scales = v.toBool(); refreshSoon(); });
}
void Inspector::applyTheme(const QVariant &theme, bool everywhere)
{
    auto *d = e ? e->host->document() : nullptr;
    if (!d || !theme.canConvert<ProSlide>()) return;
    e->endTyping(); e->flush();
    themes::apply(theme.value<ProSlide>(), d, everywhere ? std::nullopt : std::optional(QSet<QString>{e->slideID()}));
}
void Inspector::resizeSlides(const ProSize &z)
{
    if (!e) return;
    e->endTyping(); e->flush();
    if (auto *d = e->host->document()) d->edit(s("Slide size"), [&](ProPresentation &p) { slidetools::eachSlide(p, [&](ProSlide &x) { slidetools::resize(x, z, scales); }); });
    else { e->apply(s("Slide size"), [&](ProSlide &x) { slidetools::resize(x, z, scales); }); e->commit(); }
}
void Inspector::writeNotes(const QString &words, const QString &slide)
{
    if (!e || slide.isEmpty()) return;
    TextStyle look;
    look.character.size = 24;
    const auto written = [&](ProSlide &x) {
        const auto n = x.notesRTF();
        const auto old = n ? RichText::parse(*n) : RichText();
        if (old.text == words) return;
        x.setNotesRTF(words.isEmpty() ? std::nullopt : std::optional(retyped(old, words, look).rtf()));
    };
    if (slide == e->slideID()) { e->apply(s("Notes"), written); e->commit(); return; }
    // Another slide was opened before the words were written down.
    if (auto x = e->host->slide(slide)) { const auto was = *x; written(*x); if (!(*x == was)) e->host->replace(slide, *x, s("Notes")); }
}

// MARK: Builds
namespace builds {
QList<Step> steps(const ProSlide &slide)
{
    QList<Step> all, out;
    for (const auto &x : slide.elements()) { if (const auto b = buildIn(x)) all.append({b->id, x, true, *b}); if (const auto b = buildOut(x)) all.append({b->id, x, false, *b}); }
    const auto order = buildOrder(slide);
    for (const auto &id : order) for (const auto &x : all) if (sameID(x.id, id)) { out.append(x); break; }
    for (const auto &x : all) if (std::none_of(order.begin(), order.end(), [&](const QString &id) { return sameID(id, x.id); })) out.append(x);
    return out;
}
/// The stored order, completed with builds it does not mention.
static QStringList fullOrder(const ProSlide &slide) { QStringList l; for (const auto &x : steps(slide)) l.append(x.id); return l; }
void set(SlideEditor *e, bool isIn, bool on)
{
    const auto ids = e->selection();
    e->apply(on ? QStringLiteral("Add build") : QStringLiteral("Remove build"), [&](ProSlide &slide) {
        auto order = fullOrder(slide);
        auto list = slide.elements();
        for (auto &x : list) if (ids.contains(x.id())) {
            const auto old = isIn ? buildIn(x) : buildOut(x);
            if (on && !old) { const ProBuild b; if (isIn) setBuildIn(x, b); else setBuildOut(x, b); order.append(b.id); }
            if (!on && old) { if (isIn) setBuildIn(x, std::nullopt); else setBuildOut(x, std::nullopt); order.removeIf([&](const QString &id) { return sameID(id, old->id); }); }
        }
        slide.setElements(list);
        setBuildOrder(slide, order);
    });
}
void move(SlideEditor *e, const QString &id, const QString &before)
{
    e->apply(QStringLiteral("Build order"), [&](ProSlide &slide) {
        auto o = fullOrder(slide);
        const auto i = o.indexOf(id, 0, Qt::CaseInsensitive);
        if (sameID(id, before) || i < 0) return;
        const QString one = o.takeAt(i);
        const auto to = before.isEmpty() ? -1 : o.indexOf(before, 0, Qt::CaseInsensitive);
        o.insert(to < 0 ? o.size() : to, one);
        setBuildOrder(slide, o);
    });
}
}
void Inspector::addBuilds()
{
    const auto put = [this](const QString &key, Get get, Set set = {}) { add(s("build"), key, std::move(get), std::move(set)); };
    for (const bool isIn : {true, false}) {
        const QString key = isIn ? s("appear") : s("disappear"), name = isIn ? s("Appear") : s("Disappear");
        const auto first = [this, isIn]() -> std::optional<ProBuild> { if (e) for (const auto &x : e->selected()) if (const auto b = isIn ? buildIn(x) : buildOut(x)) return b; return std::nullopt; };
        const auto change = [this, isIn, name](const std::function<void(ProBuild &)> &f) { if (e) e->applySelected(name, [&](E &x) { if (auto b = isIn ? buildIn(x) : buildOut(x)) { f(*b); if (isIn) setBuildIn(x, b); else setBuildOut(x, b); } }, true); };
        put(key, [first] { return first().has_value(); }, [this, isIn](const QVariant &v) { if (e) { builds::set(e, isIn, v.toBool()); e->commit(); } });
        put(key + s("Transition"), [first]() -> QVariant { const auto b = first(); return b ? QVariant(toMap(b->transition, false)) : QVariant(); }, [first, change](const QVariant &v) { const auto b = first(); if (!b) return; const auto t = transitions::read(v.toMap(), b->transition); change([t](ProBuild &x) { x.transition = t; }); });
        put(key + s("Start"), [first]() -> QVariant { const auto b = first(); return b ? QVariant(int(b->start)) : QVariant(); }, [change](const QVariant &v) { change([v](ProBuild &x) { x.start = ProBuild::Start(v.toInt()); }); });
        put(key + s("Delay"), [first]() -> QVariant { const auto b = first(); return b ? QVariant(b->delay) : QVariant(); }, [change](const QVariant &v) { change([v](ProBuild &x) { x.delay = v.toDouble(); }); });
    }
}
void Inspector::moveStep(const QString &id, const QString &before) { if (e) { builds::move(e, id, before); e->commit(); } }
void Inspector::selectStep(int row) { if (!e) return; const auto l = builds::steps(e->slide()); if (row >= 0 && row < l.size()) e->select({l[row].element.id()}); }

// MARK: Menus
QVariantList Inspector::menu(const QString &name) const
{
    QVariantList out;
    if (!e) return out;
    const auto item = [](const QString &id, const QString &title, const QString &symbol = {}) { return QVariantMap{{s("id"), id}, {s("title"), title}, {s("symbol"), symbol}, {s("enabled"), true}}; };
    const auto objects = [&] { QVariantList l; for (const auto &x : e->elements()) if (!e->selection().contains(x.id()) && isTextBox(x)) l.append(item(x.id(), titleOf(x))); return l; };
    const auto timers = [&] { QVariantList l; for (const auto &t : e->context->workspace()->timers.items()) l.append(item(t.id.toString(QUuid::WithoutBraces).toUpper(), t.name)); return l; };
    if (name == u"shapes") for (const auto &x : readyShapes()) out.append(item(x.title, x.title, x.symbol));
    else if (name == u"objects") return objects();
    else if (name == u"timers") return timers();
    else if (name == u"inputs") { for (const auto &p : e->context->workspace()->media.items()) for (const auto &i : p.items) if (i.kind == MediaItem::Kind::Input) out.append(item(QString::number(out.size()), i.name)); }
    else if (name == u"bin") { for (const auto &p : e->context->workspace()->media.items()) for (const auto &i : p.items) if (i.kind == MediaItem::Kind::Image || i.kind == MediaItem::Kind::Video) out.append(item(i.path, i.name)); }
    else if (name == u"sizes") { for (int i = 0; i < sizes().size(); ++i) out.append(item(QString::number(i), QStringLiteral("%1   %2 × %3").arg(s(sizes()[i].title)).arg(int(sizes()[i].size.width)).arg(int(sizes()[i].size.height)))); }
    else if (name == u"links") {
        const auto l = common(e->selected(), [](const E &x) { return textLink(x); });
        const auto now = l && *l ? links::kind(**l) : std::nullopt;
        auto none = item(s("-1"), s("None"));
        none.insert(s("checked"), l && !*l);
        out.append(none);
        for (const auto &section : links::menu()) {
            out.append(QVariantMap{{s("line"), true}});
            out.append(QVariantMap{{s("heading"), section.title}});
            for (const auto k : section.kinds) {
                auto m = item(QString::number(int(k)), links::title(k));
                m.insert(s("checked"), k == now);
                m.insert(s("enabled"), k == LinkKind::Timer ? !timers().isEmpty() : k == LinkKind::Element ? !objects().isEmpty() : true);
                out.append(m);
            }
        }
    }
    return out;
}

} // namespace amvon::editor
