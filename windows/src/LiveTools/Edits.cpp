#include "Edits.h"
#include "Core/Words.h"
#include "Core/MediaFiles.h"
#include "Render/ElementStyle.h"
#include <QFileInfo>
#include <cmath>

namespace amvon {

static QVariantMap entry(const QVariant &value, const QString &title) { return {{QStringLiteral("value"), value}, {QStringLiteral("title"), title}}; }

// MARK: What a timer counts

TimerEdit::TimerEdit(QObject *parent) : QObject(parent), tools(LiveTools::instance())
{
    if (!tools) return;
    connect(&tools->context->workspace()->timers, &StoreBase::changed, this, &TimerEdit::read);
    connect(tools->context->live(), &LiveState::timersTicked, this, &TimerEdit::ticked);
    connect(tools, &LiveTools::runsChanged, this, &TimerEdit::ticked);
    spec = tools->newTimer();
}
void TimerEdit::setTimer(const QString &v) { const QUuid u(v); if (u == id) return; id = u; if (id.isNull()) renew(); else read(); emit changed(); emit ticked(); }
QVariant TimerEdit::color() const { const auto c = tools ? tools->context->live()->timerColor().value(id, ProColor(0, 0, 0, 0)) : ProColor(0, 0, 0, 0); return c.a > 0 ? QVariant(c.color()) : QVariant(); }
void TimerEdit::read()
{
    if (!tools || id.isNull()) return;
    if (const auto *t = tools->context->workspace()->timers.find(id); t && !(*t == spec)) { spec = *t; emit changed(); }
}
void TimerEdit::renew() { if (tools) spec = tools->newTimer(); emit changed(); }
void TimerEdit::change(const std::function<void(TimerSpec &)> &f, const QString &what)
{
    TimerSpec t = spec;
    f(t);
    if (t == spec) return;
    if (!id.isNull() && tools) { tools->timers().change(id, f, what); return; }
    spec = t;
    emit changed();
}
QString TimerEdit::type() const { return spec.kind.type == TimerSpec::Kind::Type::Countdown ? QStringLiteral("countdown") : spec.kind.type == TimerSpec::Kind::Type::Until ? QStringLiteral("until") : QStringLiteral("elapsed"); }
void TimerEdit::setType(const QString &v)
{
    if (v == type()) return;
    const double usual = tools ? tools->settings->config().defaults.timerSeconds : 300;
    change([&](TimerSpec &t) { t.kind = v == u"until" ? TimerSpec::Kind::until(10 * 3600) : v == u"elapsed" ? TimerSpec::Kind::elapsed(0) : TimerSpec::Kind::countdown(usual); });
}
QString TimerEdit::add()
{
    if (!tools) return {};
    const QString made = text(tools->addTimer(spec));
    renew();
    return made;
}

// MARK: How it looks

StyleEdit::StyleEdit(QObject *parent) : QObject(parent), tools(LiveTools::instance()) { if (tools) connect(tools->settings, &LiveToolsSettings::changed, this, &StyleEdit::changed); }
void StyleEdit::setOwn(bool v) { if (tools && !id.isNull() && v != own()) tools->settings->setStyle(QStringLiteral("Change timer"), tools->undo(), v ? std::optional(tools->settings->style(id)) : std::nullopt, id); }
QVariantList StyleEdit::formats() { QVariantList r; for (int i = 0; i <= int(TimerFormat::Tenths); ++i) r.append(entry(i, title(TimerFormat(i)))); return r; }
QVariantList StyleEdit::warnings() const { QVariantList r; for (const auto &w : style().warnings) r.append(QVariantMap{{"seconds", w.seconds}, {"color", w.color.color()}}); return r; }
void StyleEdit::addWarning()
{
    change([](TimerStyle &s) {
        double last = 120;
        for (qsizetype i = 0; i < s.warnings.size(); ++i) last = i ? qMin(last, s.warnings[i].seconds) : s.warnings[i].seconds;
        s.warnings.append({std::round(last / 2), timerOverrun});
    });
}
void StyleEdit::change(const std::function<void(TimerStyle &)> &f, const QString &what)
{
    if (!tools) return;
    TimerStyle s = style();
    f(s);
    if (id.isNull()) tools->settings->change(QStringLiteral("Change timer look"), tools->undo(), [](LiveToolsConfig &c) -> auto & { return c.defaults.timerStyle; }, s, what.isEmpty() ? what : QStringLiteral("style/") + what);
    else tools->settings->setStyle(QStringLiteral("Change timer"), tools->undo(), s, id, what);
}

// MARK: Slides behind props and the look

SlideEdit::SlideEdit(QObject *parent) : QObject(parent), tools(LiveTools::instance())
{
    if (!tools) return;
    auto *w = tools->context->workspace();
    connect(&w->props, &StoreBase::changed, this, [this] { if (!look) emit changed(); });
    connect(&w->timers, &StoreBase::changed, this, &SlideEdit::changed);
    connect(tools->settings, &LiveToolsSettings::changed, this, [this] { if (look) emit changed(); });
    connect(tools->context->live(), &LiveState::propsChanged, this, &SlideEdit::changed);
    connect(tools->context->live(), &LiveState::shownTimerChanged, this, [this] { if (look) emit changed(); });
}
void SlideEdit::setProp(const QString &v)
{
    const QUuid u(v);
    if (u == id) return;
    id = u;
    const auto l = slide().elements();
    chosen = l.size() == 1 ? l.first().id() : QString();
    emit changed();
}
ProSlide SlideEdit::slide() const
{
    if (!tools) return ProSlide(ProSize());
    if (look) return timerArt::shown(timerArt::slide(tools->settings->config().timerLook, propArt::canvas(*tools->context->workspace())), timing::text(300, tools->settings->config().defaults.timerStyle.format, true));
    const auto *p = spec();
    return p ? tools->slideOf(*p) : ProSlide(ProSize());
}
void SlideEdit::changeLook(const std::function<void(TimerLook &)> &f, const QString &what, const QString &name)
{
    if (!tools) return;
    TimerLook l = tools->settings->config().timerLook;
    f(l);
    tools->settings->change(name, tools->undo(), [](LiveToolsConfig &c) -> auto & { return c.timerLook; }, l, what.isEmpty() ? what : QStringLiteral("look/") + what);
}
void SlideEdit::change(const std::function<void(ProSlide &)> &f, const QString &what)
{
    if (!tools) return;
    ProSlide s = slide();
    f(s);
    const QByteArray data = s.raw.encoded();
    if (look) changeLook([&](TimerLook &l) { l.slide = data; }, what);
    else changeProp([&](PropSpec &p) { p.slide = data; }, what);
}
void SlideEdit::changeObject(const std::function<void(ProElement &)> &f, const QString &what)
{
    const int i = index();
    if (i < 0) return;
    change([&](ProSlide &s) { auto l = s.elements(); f(l[i]); s.setElements(l); }, what.isEmpty() ? what : selected() + what);
}
bool SlideEdit::isLive() const { return tools && (look ? tools->context->live()->shownTimer().has_value() : tools->context->live()->props().contains(id)); }
int SlideEdit::index() const
{
    const auto l = slide().elements();
    for (int i = 0; i < l.size(); ++i) if (l[i].id() == chosen) return i;
    // The look always has something chosen: the digits.
    if (look) for (int i = 0; i < l.size(); ++i) if (timerArt::isTimer(l[i])) return i;
    return -1;
}
static QString titleOf(const ProElement &e)
{
    const QString t = e.rtf() ? RichText::plain(e).trimmed() : QString();
    return !t.isEmpty() ? t.left(40) : !e.name().isEmpty() ? e.name() : e.fillMedia() ? QStringLiteral("Picture") : QStringLiteral("Shape");
}
QVariantList SlideEdit::objects() const { QVariantList r; const auto l = slide().elements(); for (const auto &e : l) { auto m = entry(e.id(), titleOf(e)); const auto f = e.frame(); m.insert({{"id", e.id()}, {"name", titleOf(e)}, {"x", f.x}, {"y", f.y}, {"width", f.width}, {"height", f.height}, {"rotation", e.rotation()}}); r.append(m); } return r; }
QVariantList SlideEdit::sources() const
{
    QVariantList r{entry(QStringLiteral("typed"), QStringLiteral("Typed text")), entry(QStringLiteral("clock"), QStringLiteral("Clock"))};
    for (const auto &t : timers()) r.append(entry(text(t.id), QStringLiteral("Timer: ") + t.name));
    return r;
}
QVariantMap SlideEdit::facts() const
{
    const int i = index();
    if (i < 0) return {};
    const auto s = slide();
    const ProElement e = s.elements()[i];
    const auto f = e.frame();
    const bool isDigits = look && timerArt::isTimer(e);
    QVariantMap m{{"kind", isDigits ? "digits" : e.rtf() ? "text" : e.fillMedia() ? "picture" : "shape"}, {"x", f.x}, {"y", f.y}, {"width", f.width}, {"height", f.height}, {"opacity", e.opacity()},
                  {"fills", e.fillEnabled()}, {"fillColor", e.fillColor().value_or(ProColor::white()).color()}, {"outline", e.strokeEnabled()}, {"outlineWidth", e.strokeWidth()}, {"outlineColor", e.strokeColor().color()}};
    if (e.rtf()) {
        const auto t = propArt::style(e);
        const auto l = propArt::link(e, timers());
        m.insert({{"text", RichText::plain(e)}, {"source", l.kind == propArt::Link::Kind::None ? QStringLiteral("typed") : l.kind == propArt::Link::Kind::Clock ? QStringLiteral("clock") : l.kind == propArt::Link::Kind::Timer ? text(l.timer) : QStringLiteral("other")},
                  {"font", fontbook::familyOf(t.character.font)}, {"bold", fontbook::isBold(t.character.font)}, {"alignment", t.paragraph.alignment == ProElement::Alignment::Center ? 1 : t.paragraph.alignment == ProElement::Alignment::Right ? 2 : 0},
                  {"color", t.character.color.color()}, {"shadow", e.textShadowEnabled()}, {"fit", textfit::map(e)}});
    }
    if (const auto k = propArt::shapeOf(e)) m.insert("shape", int(*k));
    if (const auto p = e.fillMedia()) { const QUrl u = p->url().value_or(QUrl()); m.insert("file", QFileInfo(u.toLocalFile()).fileName()); m.insert("missing", !tools->context->resolve(*p)); }
    return m;
}
void SlideEdit::set(const QString &what, const QVariant &v)
{
    // Typed, dragged or picked: many changes in a row that are one for the user.
    static const QStringList flowing{QStringLiteral("text"), QStringLiteral("color"), QStringLiteral("fillColor"), QStringLiteral("outlineWidth"), QStringLiteral("outlineColor"), QStringLiteral("opacity"),
                                     QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("width"), QStringLiteral("height")};
    using L = propArt::Link::Kind;
    changeObject([&](ProElement &e) {
        auto frame = [&](double ProRect::*k) { auto f = e.frame(); f.*k = v.toDouble(); e.setFrame(f); };
        if (what == u"text") propArt::setText(e, v.toString());
        else if (what == u"source") {
            const QString s = v.toString();
            if (s == u"typed") propArt::setLink(e, {}, timers());
            else if (s == u"clock") { propArt::setLink(e, {L::Clock, {}}, timers()); propArt::setText(e, QStringLiteral("10:00")); }
            else { propArt::setLink(e, {L::Timer, QUuid(s)}, timers()); propArt::setText(e, timerArt::sample); }
        }
        else if (what == u"font") propArt::setFamily(e, v.toString());
        else if (what == u"bold") propArt::setBold(e, v.toBool());
        else if (what == u"alignment") propArt::setAlignment(e, v.toInt() == 1 ? ProElement::Alignment::Center : v.toInt() == 2 ? ProElement::Alignment::Right : ProElement::Alignment::Left);
        else if (what == u"color") propArt::setColor(e, ProColor(v.value<QColor>()));
        else if (what == u"shadow") e.setTextShadowEnabled(v.toBool());
        else if (what == u"fills") e.setFillEnabled(v.toBool());
        else if (what == u"fillColor") e.setFillColor(ProColor(v.value<QColor>()));
        else if (what == u"outline") e.setStrokeEnabled(v.toBool());
        else if (what == u"outlineWidth") e.setStrokeWidth(v.toDouble());
        else if (what == u"outlineColor") e.setStrokeColor(ProColor(v.value<QColor>()));
        else if (what == u"shape") propArt::setShape(e, propArt::allShapes[qBound(0, v.toInt(), 2)]);
        else if (what == u"opacity") e.setOpacity(v.toDouble());
        else if (what == u"x") frame(&ProRect::x);
        else if (what == u"y") frame(&ProRect::y);
        else if (what == u"width") frame(&ProRect::width);
        else if (what == u"height") frame(&ProRect::height);
    }, flowing.contains(what) ? what : QString());
}
void SlideEdit::setFit(const QVariantMap &c) { changeObject([&](ProElement &e) { TextFit::edit(e, [&](TextFit &f) { textfit::take(f, c); }); }, QStringLiteral("fit")); }
void SlideEdit::place(int x, int y) { const auto size = slide().size(); changeObject([&](ProElement &e) { e.setFrame(propArt::placed(e.frame(), {x, y}, size)); }); }
bool SlideEdit::isAt(int x, int y) const
{
    const int i = index();
    if (i < 0) return false;
    const auto s = slide();
    const auto f = s.elements()[i].frame();
    return propArt::placed(f, {x, y}, s.size()) == f;
}
void SlideEdit::moveObject(const QString &object, const QRectF &f)
{
    chosen = object;
    changeObject([&](ProElement &e) { e.setFrame({f.x(), f.y(), f.width(), f.height()}); }, QStringLiteral("frame"));
}
void SlideEdit::add(const ProElement &e)
{
    chosen = e.id();
    change([&](ProSlide &s) { s.setElements(s.elements() + QList<ProElement>{e}); });
}
void SlideEdit::addText() { add(propArt::text(QStringLiteral("New text"), slide().size()).elements().first()); }
void SlideEdit::addShape(int shape) { add(propArt::shape(propArt::allShapes[qBound(0, shape, 2)], slide().size()).elements().first()); }
static std::optional<ProElement> picture(LiveTools *t, const QUrl &file, const ProSize &size)
{
    const auto home = t ? t->context->take(file.toLocalFile()) : std::nullopt;
    const auto s = home ? propArt::image(*home, size) : std::nullopt;
    if (!home) return std::nullopt;
    if (!s) { t->context->ui()->notices()->post(QStringLiteral("This picture could not be opened.")); return std::nullopt; }
    return s->elements().first();
}
void SlideEdit::addPicture(const QUrl &file) { if (const auto e = picture(tools, file, slide().size())) add(*e); }
void SlideEdit::replacePicture(const QUrl &file) { if (const auto e = picture(tools, file, slide().size())) changeObject([&](ProElement &x) { x.setFillMedia(e->fillMedia()); }); }
void SlideEdit::shift(int by)
{
    const int i = index();
    change([&](ProSlide &s) { auto l = s.elements(); if (i < 0 || i + by < 0 || i + by >= l.size()) return; l.swapItemsAt(i, i + by); s.setElements(l); });
}
void SlideEdit::removeObject() { const int i = index(); if (i < 0) return; change([&](ProSlide &s) { auto l = s.elements(); l.removeAt(i); s.setElements(l); }); select({}); }
QVariantMap SlideEdit::transition() const { const auto *p = spec(); return transitions::map(p ? p->transition : tools ? tools->settings->config().timerLook.transition : Transition()); }
void SlideEdit::setTransition(const QVariantMap &m)
{
    const auto t = transitions::read(m);
    if (look) changeLook([&](TimerLook &l) { l.transition = t; }, QStringLiteral("transition"));
    else changeProp([&](PropSpec &p) { p.transition = t; }, QStringLiteral("transition"));
}
void SlideEdit::setCovers(bool v) { change([&](ProSlide &s) { if (v && s.background().a == 0) s.setBackground(ProColor::black()); s.setDrawsBackground(v); }); }
void SlideEdit::startOver() { changeLook([](TimerLook &l) { l = TimerLook(); }, {}, QStringLiteral("Start the timer look over")); select({}); }
void SlideEdit::openInEditor() { if (!tools) return; if (look) tools->openLookInEditor(); else tools->openPropInEditor(prop()); }

// MARK: Steps of a macro

MacroEdit::MacroEdit(QObject *parent) : QObject(parent), tools(LiveTools::instance()), rows({"kind", "title", "symbol", "fields", "extras", "problem", "summary"})
{
    if (!tools) return;
    auto *w = tools->context->workspace();
    connect(&w->macros, &StoreBase::changed, this, [this] { read(); emit changed(); });
    connect(tools->settings, &LiveToolsSettings::changed, this, &MacroEdit::changed);
    // Names in the choices.
    for (StoreBase *s : {static_cast<StoreBase *>(&w->timers), static_cast<StoreBase *>(&w->props), static_cast<StoreBase *>(&w->looks), static_cast<StoreBase *>(&w->stageLayouts), static_cast<StoreBase *>(&w->screens), static_cast<StoreBase *>(&w->media), static_cast<StoreBase *>(&w->clearGroups)})
        connect(s, &StoreBase::changed, this, &MacroEdit::fill);
}
void MacroEdit::setMacro(const QString &v) { if (v == id) return; id = v; steps.clear(); read(); fill(); emit changed(); }
void MacroEdit::read()
{
    const auto *m = spec();
    const auto now = m ? m->commands : QList<Command>();
    QList<Command> mine;
    for (const auto &s : std::as_const(steps)) mine.append(s.command);
    // Steps keep their identity while this page changes them; a change from elsewhere brings new ones.
    if (mine != now) { steps.clear(); for (const auto &c : now) steps.append({newProID(), c}); }
    fill();
}
void MacroEdit::write(const QString &what) { QList<Command> l; for (const auto &s : std::as_const(steps)) l.append(s.command); change([&](MacroSpec &m) { m.commands = l; }, what); fill(); }
void MacroEdit::fill()
{
    if (!tools) return;
    QList<RowList::Row> l;
    for (const auto &s : std::as_const(steps)) {
        const auto k = commands::kind(s.command);
        l.append({s.key, {int(k), commands::title(k), commands::symbol(k), fields(s.command), extras(s.command), commands::problem(s.command, *tools->context), commands::summary(s.command, *tools->context)}});
    }
    rows.setRows(l);
}
QVariant MacroEdit::shortcut() const
{
    if (!tools) return QVariant::fromValue(nullptr);
    const auto &k = tools->settings->config().macroShortcuts;
    return k.contains(id) ? QVariant(QVariantMap{{"keyCode", k.value(id).keyCode}, {"modifiers", k.value(id).modifiers}}) : QVariant::fromValue(nullptr);
}
void MacroEdit::setShortcut(const QVariant &v)
{
    if (!tools) return;
    const auto m = v.toMap();
    const KeyShortcut s(m.value("keyCode", -1).toInt(), m.value("modifiers").toUInt());
    tools->settings->setShortcut(QStringLiteral("Change shortcut"), tools->undo(), s.isValid() ? std::optional(s) : std::nullopt, id);
}
static std::optional<Command> made(commands::Kind k, LiveTools &t, const QString &macro)
{
    // A macro that starts itself makes no sense.
    if (k == commands::Kind::Macro) { for (const auto &m : t.context->workspace()->macros.items()) if (m.id != macro) return Command::macro(m.id, m.name); return std::nullopt; }
    return commands::make(k, *t.context);
}
QVariantList MacroEdit::choices() const
{
    QVariantList r;
    if (tools) for (const auto &g : commands::groups()) {
        QVariantList l;
        for (const auto k : g.kinds) { const bool can = made(k, *tools, id).has_value(); l.append(QVariantMap{{"kind", int(k)}, {"title", can ? commands::title(k) : QStringLiteral("%1 (%2)").arg(commands::title(k), commands::missing(k).toLower())}, {"symbol", commands::symbol(k)}, {"enabled", can}}); }
        r.append(QVariantMap{{"title", g.title}, {"kinds", l}});
    }
    return r;
}
void MacroEdit::add(int kind) { if (tools) if (const auto c = made(commands::Kind(kind), *tools, id)) { steps.append({newProID(), *c}); write(); } }
void MacroEdit::runStep(const QString &step) { if (const int i = indexOf(step); i >= 0 && tools) tools->context->commands()->run(Command(steps[i].command)); }
void MacroEdit::shift(const QString &step, int by) { const int i = indexOf(step); if (i < 0 || i + by < 0 || i + by >= steps.size()) return; steps.swapItemsAt(i, i + by); write(); }
void MacroEdit::move(const QString &step, const QString &before)
{
    const int i = indexOf(step);
    if (i < 0 || step == before) return;
    const Step s = steps.takeAt(i);
    const int to = before.isEmpty() ? -1 : indexOf(before);
    steps.insert(to < 0 ? steps.size() : to, s);
    write();
}
void MacroEdit::copy(const QString &step) { if (const int i = indexOf(step); i >= 0) { steps.insert(i + 1, Step{newProID(), steps[i].command}); write(); } }
void MacroEdit::remove(const QString &step) { if (const int i = indexOf(step); i >= 0) { steps.removeAt(i); write(); } }

template<class T, class F> static QVariantList list(const QList<T> &l, F keep) { QVariantList r; for (const T &x : l) if (keep(x)) { if constexpr (std::is_same_v<decltype(x.id), QString>) r.append(entry(x.id, x.name)); else r.append(entry(text(x.id), x.name)); } return r; }
template<class T> static QVariantList list(const QList<T> &l) { return list(l, [](const T &) { return true; }); }
static QVariantMap choice(const char *name, const QString &label, const QVariantList &items, const QVariant &value, const QString &shown = {}) { return {{"type", "choice"}, {"name", QString::fromLatin1(name)}, {"label", label}, {"items", items}, {"value", value}, {"shown", shown}}; }
static QVariantMap segments(const char *name, const QVariantList &items, const QVariant &value, bool icons = false) { return {{"type", "segments"}, {"name", QString::fromLatin1(name)}, {"items", items}, {"value", value}, {"icons", icons}}; }
static QVariantMap number(const char *name, const QString &label, double value, double from, double to, int width, int decimals = 0) { return {{"type", "number"}, {"name", QString::fromLatin1(name)}, {"label", label}, {"value", value}, {"from", from}, {"to", to}, {"width", width}, {"decimals", decimals}}; }
static QVariantMap words(const QString &t) { return {{"type", "words"}, {"text", t}}; }
static QVariantMap onOff(const char *a, const char *b, bool on) { return segments("on", {entry(true, QString::fromLatin1(a)), entry(false, QString::fromLatin1(b))}, on); }

QVariantList MacroEdit::fields(const Command &c) const
{
    using K = Command::Kind;
    auto &x = *tools->context;
    const auto &ws = *x.workspace();
    const QString mine = text(c.id);
    const auto timer = [&] { return choice("id", QStringLiteral("Timer"), list(ws.timers.items()), mine); };
    switch (c.kind) {
    case K::Clear: {
        QVariantList l;
        for (const auto a : allLayers) if (a != OutputLayer::Mask) l.append(entry(int(a), title(a)));
        return {choice("layer", QStringLiteral("Layer"), l, int(c.layer))};
    }
    case K::ClearGroup: return {choice("id", QStringLiteral("Clear group"), list(ws.clearGroups.items()), mine)};
    case K::Look: return {choice("id", QStringLiteral("Look"), list(ws.looks.items()), mine)};
    case K::StageLayout: return {choice("layout", QStringLiteral("Stage layout"), list(ws.stageLayouts.items()), text(c.layout)), words(QStringLiteral("on")), choice("id", QStringLiteral("Stage screen"), list(ws.screens.items(), [](const ScreenSpec &s) { return s.isStage; }), mine)};
    case K::Macro: {
        const auto *m = macros::find(c.text, c.name, ws.macros.items());
        return {choice("macro", QStringLiteral("Macro"), list(ws.macros.items(), [&](const MacroSpec &s) { return s.id != id; }), c.text, m ? m->name : c.name.isEmpty() ? QString() : c.name + QStringLiteral(" (missing)"))};
    }
    case K::Timer: {
        auto item = [](int v, const char *t, const char *s) { auto m = entry(v, QString::fromLatin1(t)); m.insert(QStringLiteral("symbol"), QString::fromLatin1(s)); return m; };
        return {timer(), segments("timerCommand", {item(0, "Start", "play.fill"), item(1, "Stop", "pause.fill"), item(2, "Reset", "arrow.counterclockwise")}, int(c.timerCommand), true)};
    }
    case K::ShowTimer: return {timer(), onOff("Show", "Hide", c.on)};
    case K::AdjustTimer: return {timer(), number("by", QStringLiteral("Seconds to add"), c.by, -20000, 20000, 64, 1), words(QStringLiteral("s"))};
    case K::Prop: return {choice("id", QStringLiteral("Prop"), list(ws.props.items()), mine), onOff("Show", "Hide", c.on)};
    case K::Media: case K::Audio: return {QVariantMap{{"type", "media"}, {"audio", c.kind == K::Audio}, {"label", c.kind == K::Audio ? "Audio" : "Media"}, {"shown", c.item && !c.item->path.isEmpty() ? c.item->name : QString()}, {"value", c.item ? c.item->path : QString()}}};
    case K::Playlist: return {choice("id", QStringLiteral("Playlist"), list(commands::djPlaylists(ws)), mine), segments("playlistCommand", {entry(1, QStringLiteral("Play")), entry(0, QStringLiteral("Play or stop"))}, int(c.playlistCommand))};
    case K::VideoInput: return {choice("id", QStringLiteral("Video input"), list(commands::inputs(ws)), mine)};
    case K::Slide: return {QVariantMap{{"type", "presentation"}, {"label", "Presentation"}, {"shown", QFileInfo(c.text).completeBaseName()}, {"value", c.text}}};
    case K::Timeline: return {QVariantMap{{"type", "presentation"}, {"label", "Presentation"}, {"shown", QFileInfo(c.text).completeBaseName()}, {"value", c.text}}, onOff("Play", "Stop", c.on)};
    case K::Record: return {onOff("Start", "Stop", c.on)};
    case K::Midi: {
        QVariantList l;
        for (const auto k : MidiParts::kinds) l.append(entry(int(k), MidiParts::title(k)));
        l.append(entry(0, QStringLiteral("Bytes")));
        const auto m = MidiParts::from(c.bytes);
        return {choice("midiKind", QStringLiteral("MIDI message"), l, m ? int(m->kind) : 0)};
    }
    case K::ClearAll: case K::NextSlide: case K::PreviousSlide: case K::Message: case K::HideMessage: case K::StageMessage: break;
    }
    return {};
}
QVariantList MacroEdit::extras(const Command &c) const
{
    using K = Command::Kind;
    if (c.kind == K::Slide && !c.text.isEmpty()) {
        // Opening the file is fine here: the page shows a handful of steps, and documents stay open once read.
        const QString path = tools->context->workspace()->locate(c.text);
        auto *d = QFileInfo::exists(path) ? tools->context->documents()->document(path) : nullptr;
        if (!d || d->sequence().isEmpty()) return {};
        QVariantList l;
        const auto &seq = d->sequence();
        for (qsizetype i = 0; i < seq.size(); ++i) {
            QString first;
            if (const auto s = seq[i].cue.slide()) for (const auto &e : s->elements()) if (e.rtf()) if (first = RichText::plain(e).simplified(); !first.isEmpty()) break;
            l.append(entry(seq[i].cue.id(), QStringLiteral("%1 · %2").arg(QString::number(i + 1), seq[i].group.name()) + (first.isEmpty() ? QString() : QStringLiteral(" · ") + first.left(40))));
        }
        return {choice("cue", QStringLiteral("Slide"), l, c.name)};
    }
    if (c.kind == K::Midi) {
        const auto m = MidiParts::from(c.bytes);
        if (!m) return {QVariantMap{{"type", "bytes"}, {"name", "bytes"}, {"label", "Bytes"}, {"value", MidiParts::hex(c.bytes)}}};
        QVariantList l{words(QStringLiteral("Channel")), number("channel", QStringLiteral("Channel"), m->channel, 1, 16, 46), words(MidiParts::firstName(m->kind)), number("first", MidiParts::firstName(m->kind), m->first, 0, 127, 46)};
        if (m->kind == MidiParts::Kind::NoteOn || m->kind == MidiParts::Kind::NoteOff) l.append(words(MidiParts::noteName(m->first)));
        if (const QString s = MidiParts::secondName(m->kind); !s.isEmpty()) { l.append(words(s)); l.append(number("second", s, m->second, 0, 127, 46)); }
        return l;
    }
    return {};
}
void MacroEdit::set(const QString &step, const QString &field, const QVariant &v)
{
    const int i = indexOf(step);
    if (i < 0 || !tools) return;
    Command &c = steps[i].command;
    auto midi = [&](const std::function<void(MidiParts &)> &f) { auto m = MidiParts::from(c.bytes).value_or(MidiParts()); f(m); c.bytes = m.bytes(); };
    if (field == u"id") c.id = QUuid(v.toString());
    else if (field == u"layout") c.layout = QUuid(v.toString());
    else if (field == u"layer") c.layer = OutputLayer(v.toInt());
    else if (field == u"macro") { c.text = v.toString(); const auto *m = tools->context->workspace()->macros.find(c.text); c.name = m ? m->name : QString(); }
    else if (field == u"on") c.on = v.toBool();
    else if (field == u"by") c.by = v.toDouble();
    else if (field == u"timerCommand") c.timerCommand = Command::TimerCommand(qBound(0, v.toInt(), 2));
    else if (field == u"playlistCommand") c.playlistCommand = Command::PlaylistCommand(qBound(0, v.toInt(), 1));
    else if (field == u"presentation") {
        const bool same = c.text == v.toString();
        c.text = v.toString();
        if (!same && c.kind == Command::Kind::Slide) { auto *d = tools->context->documents()->document(c.text); c.name = d && !d->sequence().isEmpty() ? d->sequence().first().cue.id() : QString(); }
    }
    else if (field == u"cue") c.name = v.toString();
    else if (field == u"midiKind") { if (v.toInt()) midi([&](MidiParts &m) { m.kind = MidiParts::Kind(v.toInt()); }); else if (MidiParts::from(c.bytes)) c.bytes = {0xF0, 0xF7}; }
    else if (field == u"channel") midi([&](MidiParts &m) { m.channel = v.toInt(); });
    else if (field == u"first") midi([&](MidiParts &m) { m.first = v.toInt(); });
    else if (field == u"second") midi([&](MidiParts &m) { m.second = v.toInt(); });
    else if (field == u"bytes") { if (const auto b = MidiParts::fromHex(v.toString())) c.bytes = *b; }
    // Numbers are typed or stepped through; everything else is chosen once.
    static const QStringList flowing{QStringLiteral("by"), QStringLiteral("channel"), QStringLiteral("first"), QStringLiteral("second"), QStringLiteral("bytes")};
    write(flowing.contains(field) ? step + field : QString());
}
QVariantList MacroEdit::bins(bool audio) const
{
    QVariantList r;
    if (tools) for (const auto &p : tools->context->workspace()->media.items()) {
        if (p.isAudio != audio) continue;
        QVariantList l;
        for (const auto &m : p.items) if (m.kind != MediaItem::Kind::Input) l.append(QVariantMap{{"value", text(m.id)}, {"title", m.name}, {"path", m.path}});
        if (!l.isEmpty()) r.append(QVariantMap{{"title", p.name}, {"items", l}});
    }
    return r;
}
void MacroEdit::setMedia(const QString &step, const QString &item)
{
    const int i = indexOf(step);
    if (i < 0 || !tools) return;
    for (const auto &p : tools->context->workspace()->media.items()) for (const auto &m : p.items) if (m.id == QUuid(item)) { steps[i].command.item = m; write(); return; }
}
void MacroEdit::setMediaFile(const QString &step, const QUrl &file)
{
    const int i = indexOf(step);
    if (i < 0) return;
    const QString path = files::standard(file.toLocalFile());
    const auto kind = steps[i].command.kind == Command::Kind::Audio ? MediaItem::Kind::Audio : mediafiles::kind(path).value_or(MediaItem::Kind::Video);
    steps[i].command.item = MediaItem(QFileInfo(path).completeBaseName(), path, kind);
    write();
}
QVariantList MacroEdit::presentations(const QString &search) const
{
    QVariantList r;
    if (!tools) return r;
    const auto &ws = *tools->context->workspace();
    const SearchText wanted(search);
    for (const auto &l : ws.libraries()) for (const auto &p : ws.presentations(l)) {
        const QString name = QFileInfo(p).completeBaseName();
        if (wanted.matches(name)) r.append(QVariantMap{{"path", p}, {"title", name}, {"library", l.name}});
        if (r.size() >= 200) return r;
    }
    return r;
}

} // namespace amvon
