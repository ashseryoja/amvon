#include "ScreensPage.h"
#include "Render/LiveValues.h"
#include "ScreensModel.h"
#include <QDesktopServices>
#include <cmath>

namespace amvon::setup {

using Arrangement = ScreenSpec::Arrangement;
using TargetType = OutputTarget::Kind::Type;

static const QList<std::pair<Arrangement::Type, std::pair<const char *, const char *>>> arrangements{
    {Arrangement::Type::Single, {"single", "One output"}}, {Arrangement::Type::Mirror, {"mirror", "Mirrored"}}, {Arrangement::Type::Grid, {"grid", "Grid"}}, {Arrangement::Type::EdgeBlend, {"blend", "Edge blend"}}};
static const char *kindName(TargetType t) { static const char *const n[] = {"none", "display", "window", "ndi", "syphon"}; return n[int(t)]; }

ScreensPage::ScreensPage(ScreensModel *m) : model(m)
{
    auto *ws = m->context->workspace();
    const auto again = [this] { refresh(); };
    connect(&ws->screens, &StoreBase::changed, this, again);
    connect(&ws->stageLayouts, &StoreBase::changed, this, again);
    for (const auto s : {&OutputController::displaysChanged, &OutputController::planChanged, &OutputController::checkChanged, &OutputController::patternsChanged, &OutputController::signalStatesChanged}) connect(m->outputs, s, this, again);
    connect(m->context->live(), &LiveState::audienceEnabledChanged, this, again);
    connect(m->context->live(), &LiveState::stageEnabledChanged, this, again);
    addMenus();
    refresh();
}

std::optional<ScreenSpec> ScreensPage::selected() const
{
    const auto &store = model->context->workspace()->screens;
    if (const auto *s = store.find(model->screen)) return *s;
    // The first one people see: the audience is listed before the stage.
    for (const bool stage : {false, true}) for (const auto &s : store.items()) if (s.isStage == stage) return s;
    return std::nullopt;
}
int ScreensPage::output() const { const auto s = selected(); return s ? qBound(0, chosenOutput, qMax(0, int(regions(*s).size()) - 1)) : 0; }
void ScreensPage::choose(const QString &id) { if (QUuid(id) != (selected() ? selected()->id : QUuid())) chosenOutput = 0; model->screen = QUuid(id); refresh(); }
void ScreensPage::chooseOutput(int i) { chosenOutput = i; refresh(); }

// MARK: Showing

void ScreensPage::refresh()
{
    const auto now = selected();
    const auto *o = model->outputs;
    const auto states = o->signalStates();
    QList<Rows::Row> lists[2];
    for (const auto &s : model->context->workspace()->screens.items()) {
        const bool onAir = std::any_of(o->plan().items.begin(), o->plan().items.end(), [&](const auto &i) { return i.key.screen == s.id; });
        QString wrong;
        for (const auto &p : o->check().problems) if (p.key.screen == s.id) { wrong = p.text(); break; }
        int receivers = 0;
        for (auto i = states.begin(); i != states.end(); ++i) if (i.key().screen == s.id) receivers += i->receivers;
        const QString id = text(s.id);
        lists[s.isStage].append({id, {{"id", id}, {"name", s.name}, {"detail", (!s.outputs.isEmpty() && isNDI(s.outputs.first()) ? QStringLiteral("NDI, ") : QString()) + text(s.size)},
                                      {"onAir", onAir}, {"problem", wrong}, {"receivers", receivers}, {"selected", now && now->id == s.id}}});
    }
    audienceRows.set(lists[0]);
    stageRows.set(lists[1]);

    screenMap = now ? describe(*now) : QVariantMap();
    targetMap = now ? describeTarget(*now) : QVariantMap();
    problemList.clear();
    QList<Rows::Row> boxes;
    if (now) {
        const auto parts = regions(*now);
        const int chosen = output();
        for (const auto &r : parts) {
            const QString name = title(now->outputs[r.index], o->displays());
            boxes.append({QString::number(r.index), {{"index", r.index}, {"name", name}, {"label", parts.size() == 1 ? name : QStringLiteral("%1. %2").arg(r.index + 1).arg(name)}, {"selected", r.index == chosen}, {"part", r.region}}});
        }
        const bool on = now->isStage ? model->context->live()->stageEnabled() : model->context->live()->audienceEnabled();
        for (const auto &p : o->check().problems) {
            if (p.key.screen != now->id || p.key.output != chosen) continue;
            using K = OutputPlan::Problem::Kind;
            problemList.append(QVariantMap{{"text", p.text()}, {"quiet", p.kind == K::NotAssigned}, {"action", p.kind == K::CoversOperator && on ? "cover" : p.kind == K::NeedsNDI ? "ndi" : ""}});
        }
    }
    outputRows.set(boxes);
    emit changed();
}
QVariantMap ScreensPage::describe(const ScreenSpec &s) const
{
    const auto &a = s.arrangement;
    QString name, words;
    for (const auto &[t, n] : arrangements) if (t == a.type) { name = QLatin1String(n.first); words = QLatin1String(n.second); }
    const auto p = model->outputs->pattern(s.id);
    return {{"id", text(s.id)}, {"name", s.name}, {"size", text(s.size)}, {"isStage", s.isStage}, {"background", s.background.color()}, {"arrangement", name}, {"arrangementTitle", words},
            {"rows", a.rows}, {"columns", a.columns}, {"count", outputCount(s)}, {"overlap", a.overlap}, {"layout", StageValues::layout(s.id, *model->context->workspace()).name},
            {"pattern", p ? title(*p) : QString()}, {"aspect", s.size.width / qMax(1.0, s.size.height)}};
}
bool ScreensPage::isOwnFormat(const ScreenSpec &s, const OutputTarget &t) const { return model->wantsOwnFormat == s.id || !SignalFormat::of(outputSize(s), t.ndi.value_or(NDISignal())); }
/// Values of the chosen output: percentages and pixels as people type them, fractions for the sliders.
QVariantMap ScreensPage::describeTarget(const ScreenSpec &s) const
{
    const int n = output();
    if (n >= s.outputs.size()) return {};
    const auto &t = s.outputs[n];
    const auto signal = t.ndi.value_or(NDISignal());
    const auto one = outputSize(s);
    const auto format = SignalFormat::of(one, signal);
    const auto part = partOf(t.frame);
    const auto shown = model->wantsOwnPart == s.id ? DisplayPart::Own : part.part;
    const auto percent = [](double v) { return std::round(v * 1000) / 10; };
    QVariantList corners;
    bool straight = true;
    for (int i = 0; i < 4; ++i) {
        const auto c = t.corners.size() == 4 ? t.corners[i] : ProSize{0, 0};
        straight &= c.width == 0 && c.height == 0;
        const bool right = i == 1 || i == 2, low = i > 1;
        corners.append(QVariantMap{{"x", (right ? 1 : 0) + c.width}, {"y", (low ? 1 : 0) + c.height}, {"across", std::round(qAbs(c.width) * one.width)}, {"down", std::round(qAbs(c.height) * one.height)}});
    }
    const char *alpha = t.alphaKey ? "key" : !isNDI(t) || signal.alpha == NDISignal::Alpha::None ? "none" : signal.alpha == NDISignal::Alpha::Straight ? "straight" : "premultiplied";
    return {{"title", title(t, model->outputs->displays())}, {"kind", kindName(t.kind.type)}, {"signalName", t.kind.name}, {"isOwnFormat", isOwnFormat(s, t)}, {"format", format ? format->title : QString()}, {"rate", SignalFormat::rate(signal)},
            {"width", std::round(one.width)}, {"height", std::round(one.height)}, {"delay", t.delayFrames}, {"sendsSound", signal.sendsSound}, {"groups", signal.groups}, {"signal", signalText(s)},
            {"part", title(shown)}, {"isOwnPart", shown == DisplayPart::Own}, {"isWhole", shown == DisplayPart::Full}, {"partColumns", grid(shown).width()}, {"partRows", grid(shown).height()}, {"partCell", part.cell},
            {"partLeft", percent(t.frame.x)}, {"partTop", percent(t.frame.y)}, {"partWidth", percent(t.frame.width)}, {"partHeight", percent(t.frame.height)},
            {"red", t.red}, {"green", t.green}, {"blue", t.blue}, {"gamma", t.gamma}, {"black", t.black}, {"isPlain", t.red == 0 && t.green == 0 && t.blue == 0 && t.gamma == 0 && t.black == 0},
            {"cornersEnabled", t.cornersEnabled}, {"corners", corners}, {"isStraight", straight}, {"mostAcross", std::round(one.width * 0.45)}, {"mostDown", std::round(one.height * 0.45)}, {"alpha", alpha}};
}
QString ScreensPage::signalText(const ScreenSpec &s) const
{
    const bool on = s.isStage ? model->context->live()->stageEnabled() : model->context->live()->audienceEnabled();
    const auto states = model->outputs->signalStates();
    const auto i = states.constFind(OutputPlan::Key{s.id, output()});
    if (!on || i == states.constEnd()) return QStringLiteral("Others in the network see it while %1 is on.").arg(s.isStage ? QStringLiteral("Stage") : QStringLiteral("Audience"));
    switch (i->state) {
    case SignalState::State::Starting: break;
    case SignalState::State::Failed: return QStringLiteral("The signal could not start. Another program may already send one of this name.");
    case SignalState::State::Sending: return QStringLiteral("In the network as “%1”. ").arg(i->name) + (i->receivers == 0 ? QStringLiteral("Nobody receives it yet.") : QStringLiteral("Received by %1.").arg(i->receivers));
    }
    return QStringLiteral("Starting…");
}

QList<QRectF> ScreensPage::frames(const ScreenSpec &s, const QSizeF &room)
{
    const auto r = regions(s);
    const double gap = 8, a = s.size.width / qMax(s.size.height, 1.0);
    const auto fit = [a](double w, double h) { const double k = qMin(w / a, h); return QSizeF(qMax(k * a, 1.0), qMax(k, 1.0)); };
    QList<QRectF> l;
    if (s.arrangement.type == Arrangement::Type::Mirror && r.size() > 1) {
        const int n = int(r.size());
        int columns = 1;
        QSizeF box(0, 0);
        for (int c = 1; c <= n; ++c) {
            const int rows = (n + c - 1) / c;
            const auto b = fit((room.width() - (c - 1) * gap) / c, (room.height() - (rows - 1) * gap) / rows);
            if (b.width() > box.width()) { box = b; columns = c; }
        }
        const int rows = (n + columns - 1) / columns;
        const double left = (room.width() - columns * box.width() - (columns - 1) * gap) / 2, top = (room.height() - rows * box.height() - (rows - 1) * gap) / 2;
        for (int i = 0; i < n; ++i) l.append(QRectF(QPointF(left + i % columns * (box.width() + gap), top + i / columns * (box.height() + gap)), box));
        return l;
    }
    const auto w = fit(room.width(), room.height());
    const double left = (room.width() - w.width()) / 2, top = (room.height() - w.height()) / 2, space = s.arrangement.type == Arrangement::Type::Single ? 0 : 2;
    for (const auto &x : r) l.append(QRectF(left + x.region.x() * w.width(), top + x.region.y() * w.height(), qMax(x.region.width() * w.width() - space, 1.0), qMax(x.region.height() * w.height() - space, 1.0)));
    return l;
}
QVariantList ScreensPage::frames(double w, double h) const { QVariantList l; if (const auto s = selected()) for (const auto &r : frames(*s, {w, h})) l.append(r); return l; }

// MARK: Changing

void ScreensPage::editScreen(const std::function<void(ScreenSpec &)> &change) { if (const auto s = selected()) model->context->workspace()->screens.editItem(s->id, change); }
void ScreensPage::editTarget(const std::function<void(OutputTarget &)> &change) { const int n = output(); editScreen([&](ScreenSpec &s) { if (n < s.outputs.size()) change(s.outputs[n]); }); }
void ScreensPage::sendTo(const Destination &d) { const int n = output(); editScreen([&](ScreenSpec &s) { send(s, n, d); }); }
QString ScreensPage::signalName(const OutputTarget &t) const { return isNDI(t) ? t.kind.name : model->freeSignalName(); }
void ScreensPage::place(const ProRect &part)
{
    const int n = output();
    const auto displays = model->outputs->displays();
    editScreen([&](ScreenSpec &s) { if (n >= s.outputs.size()) return; s.outputs[n].frame = part; if (const auto d = displayOf(s.outputs[n], displays)) fit(s, n, *d); });
}
/// More or fewer outputs of the same size: copies, or projectors side by side.
void ScreensPage::resize(int count)
{
    editScreen([&](ScreenSpec &s) {
        const auto one = outputSize(s);
        while (s.outputs.size() < count) s.outputs.append(OutputTarget());
        while (s.outputs.size() > count) s.outputs.removeLast();
        fill(s, one);
    });
}
void ScreensPage::arrange(Arrangement::Type type)
{
    const auto now = selected();
    if (!now || now->arrangement.type == type) return;
    chosenOutput = 0;
    editScreen([&](ScreenSpec &s) {
        if (type == Arrangement::Type::Mirror && s.outputs.size() < 2) s.outputs.append(OutputTarget());
        rearrange(s, {type, 1, type == Arrangement::Type::Grid ? 2 : 1, type == Arrangement::Type::EdgeBlend ? 0.15 : 0});
    });
}
void ScreensPage::put(const QString &f, const QVariant &v)
{
    const double d = v.toDouble();
    const auto regrid = [&](int rows, int columns) { editScreen([&](ScreenSpec &s) { rearrange(s, {Arrangement::Type::Grid, qBound(1, rows, 8), qBound(1, columns, 8), 0}); }); };
    const auto percent = [&](double ProRect::*side) { const auto s = selected(); if (!s) return; auto r = s->outputs.value(output()).frame; r.*side = d / 100; place(r); };
    const auto signal = [&](const std::function<void(NDISignal &)> &change) { editTarget([&](OutputTarget &t) { auto n = t.ndi.value_or(NDISignal()); change(n); t.ndi = n; }); };
    const auto now = selected();
    if (!now) return;
    if (f == u"name") { const QString n = v.toString().trimmed(); if (!n.isEmpty()) editScreen([&](ScreenSpec &s) { s.name = n; }); }
    else if (f == u"background") editScreen([&](ScreenSpec &s) { s.background = ProColor(v.value<QColor>()); });
    else if (f == u"count") resize(qBound(now->arrangement.type == Arrangement::Type::EdgeBlend ? 2 : 1, v.toInt(), now->arrangement.type == Arrangement::Type::EdgeBlend ? 8 : 12));
    else if (f == u"rows") regrid(v.toInt(), now->arrangement.columns);
    else if (f == u"columns") regrid(now->arrangement.rows, v.toInt());
    else if (f == u"overlap") editScreen([&](ScreenSpec &s) { rearrange(s, {Arrangement::Type::EdgeBlend, 1, 1, std::round(qBound(0.0, d, 0.5) * 100) / 100}); });
    else if (f == u"signalName") { const QString n = v.toString().trimmed(); if (!n.isEmpty()) editTarget([&](OutputTarget &t) { t.kind.name = n; }); }
    else if (f == u"width") editScreen([&](ScreenSpec &s) { fill(s, {qBound(16.0, d, 8192.0), outputSize(s).height}); });
    else if (f == u"height") editScreen([&](ScreenSpec &s) { fill(s, {outputSize(s).width, qBound(16.0, d, 8192.0)}); });
    else if (f == u"delay") editTarget([&](OutputTarget &t) { t.delayFrames = qBound(0, v.toInt(), 60); });
    else if (f == u"sendsSound") signal([&](NDISignal &n) { n.sendsSound = v.toBool(); });
    else if (f == u"groups") signal([&](NDISignal &n) { n.groups = v.toString().trimmed(); });
    else if (f == u"partLeft") percent(&ProRect::x);
    else if (f == u"partTop") percent(&ProRect::y);
    else if (f == u"partWidth") percent(&ProRect::width);
    else if (f == u"partHeight") percent(&ProRect::height);
    else if (f == u"partCell") place(cell(partOf(now->outputs.value(output()).frame).part, v.toInt()));
    else if (f == u"red") editTarget([&](OutputTarget &t) { t.red = qBound(-1.0, d, 1.0); });
    else if (f == u"green") editTarget([&](OutputTarget &t) { t.green = qBound(-1.0, d, 1.0); });
    else if (f == u"blue") editTarget([&](OutputTarget &t) { t.blue = qBound(-1.0, d, 1.0); });
    else if (f == u"gamma") editTarget([&](OutputTarget &t) { t.gamma = qBound(-1.0, d, 1.0); });
    else if (f == u"black") editTarget([&](OutputTarget &t) { t.black = qBound(0.0, d, 1.0); });
    else if (f == u"cornersEnabled") editTarget([&](OutputTarget &t) { t.cornersEnabled = v.toBool(); });
    else if (f.startsWith(u"across") || f.startsWith(u"down")) {
        // Kept as a part of the length, measured to the right and down.
        const bool across = f.startsWith(u"across");
        const int n = f.back().digitValue();
        const auto one = outputSize(*now);
        const bool isFar = across ? n == 1 || n == 2 : n > 1;
        const double part = qBound(0.0, d / qMax(across ? one.width : one.height, 1.0), 0.45) * (isFar ? -1 : 1);
        editTarget([&](OutputTarget &t) { if (t.corners.size() != 4) t.corners = OutputTarget().corners; (across ? t.corners[n].width : t.corners[n].height) = part == 0 ? 0 : part; });
    } else if (f == u"alpha") {
        const QString a = v.toString();
        editTarget([&](OutputTarget &t) {
            t.alphaKey = a == u"key";
            if (!isNDI(t)) return;
            auto n = t.ndi.value_or(NDISignal());
            n.alpha = a == u"straight" ? NDISignal::Alpha::Straight : a == u"premultiplied" ? NDISignal::Alpha::Premultiplied : NDISignal::Alpha::None;
            t.ndi = n;
        });
    } else qWarning("Amvon: a screen has no value named %s", qPrintable(f));
}
void ScreensPage::resetColours() { editTarget([](OutputTarget &t) { t.red = t.green = t.blue = t.gamma = t.black = 0; }); }
void ScreensPage::resetCorners() { editTarget([](OutputTarget &t) { t.corners = OutputTarget().corners; }); }
void ScreensPage::moveCorner(int n, double x, double y)
{
    if (n < 0 || n > 3) return;
    const bool right = n == 1 || n == 2, low = n > 1;
    const ProSize c{right ? qBound(-0.45, x - 1, 0.0) : qBound(0.0, x, 0.45), low ? qBound(-0.45, y - 1, 0.0) : qBound(0.0, y, 0.45)};
    editTarget([&](OutputTarget &t) { if (t.corners.size() != 4) t.corners = OutputTarget().corners; t.corners[n] = c; });
}
void ScreensPage::move(const QString &id, int by) { model->moveScreen(QUuid(id), by); }
void ScreensPage::duplicate(const QString &id) { if (const auto n = model->duplicateScreen(QUuid(id))) choose(text(*n)); }
void ScreensPage::remove(const QString &id) { chosenOutput = 0; model->deleteScreen(QUuid(id)); }
void ScreensPage::editLayout() { if (const auto s = selected()) model->layout = StageValues::layout(s->id, *model->context->workspace()).id; model->setSection(QStringLiteral("stage")); }
void ScreensPage::solve(const QString &action)
{
    if (action == u"ndi") { QDesktopServices::openUrl(QUrl(QStringLiteral("https://ndi.video/tools/"))); return; }
    const auto s = selected();
    if (!s || action != u"cover") return;
    for (const auto &p : model->outputs->check().problems) if (p.key == OutputPlan::Key{s->id, output()} && p.kind == OutputPlan::Problem::Kind::CoversOperator) { model->outputs->askAgain(p.display); return; }
}

// MARK: Menus

void ScreensPage::addMenus()
{
    using E = MenuEntry;
    auto &m = model->menus;
    static const QList<ProSize> sizes{{1280, 720}, {1920, 1080}, {3840, 2160}};
    // Everything a new screen can be shown on.
    m.add(QStringLiteral("newScreen"), [this](const QString &which) {
        const bool stage = which == u"stage";
        const auto add = [this, stage](const Destination &d, const Arrangement &a = {}, std::optional<ProSize> size = {}) { chosenOutput = 0; model->addScreen(stage, d, a, size); };
        QList<E> l, formats, windows, places;
        if (!model->outputs->displays().isEmpty()) l.append(E::heading(QStringLiteral("Displays")));
        for (const auto &d : model->outputs->displays()) l.append(E::item(QStringLiteral("%1, %2").arg(d.name, d.summary()), [=] { add(Destination::to(d)); }));
        for (const auto &f : SignalFormat::all()) formats.append(E::item(f.title, [=, this] { add(Destination::ndi(f, model->freeSignalName())); }));
        formats.append(E::line());
        formats.append(E::item(QStringLiteral("Own size…"), [=, this] { add(Destination::ndi(SignalFormat::usual(), model->freeSignalName())); model->wantsOwnFormat = model->screen; refresh(); }));
        for (const auto &s : sizes) {
            windows.append(E::item(text(s), [=] { add(Destination::window(), {}, s); }));
            places.append(E::item(text(s), [=] { add(Destination::nowhere(), {}, s); }));
        }
        l += {E::heading(QStringLiteral("Network")), E::menu(QStringLiteral("NDI signal"), formats), E::heading(QStringLiteral("On this computer")), E::menu(QStringLiteral("Window"), windows), E::menu(QStringLiteral("Placeholder"), places),
              E::heading(QStringLiteral("Several outputs")), E::item(QStringLiteral("Mirrored"), [=] { add(Destination::nowhere(), {Arrangement::Type::Mirror, 1, 1, 0}); }),
              E::item(QStringLiteral("Grid"), [=] { add(Destination::nowhere(), {Arrangement::Type::Grid, 1, 2, 0}); }), E::item(QStringLiteral("Edge blend"), [=] { add(Destination::nowhere(), {Arrangement::Type::EdgeBlend, 1, 1, 0.15}); })};
        return l;
    });
    m.add(QStringLiteral("screen"), [this](const QString &id) {
        const auto *s = model->context->workspace()->screens.find(QUuid(id));
        if (!s) return QList<E>();
        const auto &rows = (s->isStage ? stageRows : audienceRows).rows();
        const QString name = s->name;
        return QList<E>{E::item(QStringLiteral("Move up"), [=, this] { move(id, -1); }, !rows.isEmpty() && rows.first().key != text(s->id)), E::item(QStringLiteral("Move down"), [=, this] { move(id, 1); }, !rows.isEmpty() && rows.last().key != text(s->id)),
                        E::item(QStringLiteral("Duplicate"), [=, this] { duplicate(id); }), E::line(), E::danger(QStringLiteral("Delete…"), [=, this] { emit askDelete(id, name); })};
    });
    m.add(QStringLiteral("arrangement"), [this](const QString &) {
        QList<E> l;
        const auto s = selected();
        for (const auto &[t, n] : arrangements) l.append(E::tick(QLatin1String(n.second), s && s->arrangement.type == t, [this, t = t] { arrange(t); }));
        return l;
    });
    m.add(QStringLiteral("output"), [this](const QString &) {
        const auto s = selected();
        if (!s) return QList<E>();
        const auto t = s->outputs.value(output());
        const auto displays = model->outputs->displays();
        const auto here = displayOf(t, displays);
        QList<E> l, formats;
        if (!displays.isEmpty()) l.append(E::heading(QStringLiteral("Displays")));
        int n = 0;
        for (const auto &d : displays) l.append(E::tick(QStringLiteral("%1. %2, %3").arg(++n).arg(d.name, d.summary()), here && here->id == d.id, [=, this] { sendTo(Destination::to(d)); }));
        if (t.kind.type == TargetType::Display && !here) l += {E::heading(QStringLiteral("Not connected")), E::tick(t.kind.name, true, {})};
        const auto now = isNDI(t) ? SignalFormat::of(outputSize(*s), t.ndi.value_or(NDISignal())) : std::nullopt;
        for (const auto &f : SignalFormat::all()) formats.append(E::tick(f.title, now == f, [=, this] { model->wantsOwnFormat.reset(); sendTo(Destination::ndi(f, signalName(t))); }));
        l += {E::heading(QStringLiteral("Network")), E::menu(QStringLiteral("NDI signal"), formats), E::heading(QStringLiteral("On this computer")),
              E::tick(QStringLiteral("Window"), t.kind.type == TargetType::Window, [this] { sendTo(Destination::window()); }), E::tick(QStringLiteral("No output"), t.kind.type == TargetType::None, [this] { sendTo(Destination::nowhere()); })};
        return l;
    });
    m.add(QStringLiteral("format"), [this](const QString &) {
        const auto s = selected();
        if (!s) return QList<E>();
        const auto t = s->outputs.value(output());
        const bool own = isOwnFormat(*s, t);
        const auto now = SignalFormat::of(outputSize(*s), t.ndi.value_or(NDISignal()));
        QList<E> l;
        for (const auto &f : SignalFormat::all()) l.append(E::tick(f.title, !own && now == f, [=, this] { model->wantsOwnFormat.reset(); sendTo(Destination::ndi(f, signalName(t))); refresh(); }));
        return l + QList<E>{E::line(), E::tick(QStringLiteral("Own size"), own, [this, id = s->id] { model->wantsOwnFormat = id; refresh(); })};
    });
    m.add(QStringLiteral("rate"), [this](const QString &) {
        const auto s = selected();
        QList<E> l;
        const auto n = s ? s->outputs.value(output()).ndi.value_or(NDISignal()) : NDISignal();
        for (const auto &r : SignalFormat::rates()) l.append(E::tick(QLatin1String(r.title), n.rateN == r.n && n.rateD == r.d, [this, r] { editTarget([&](OutputTarget &t) { auto x = t.ndi.value_or(NDISignal()); x.rateN = r.n; x.rateD = r.d; t.ndi = x; }); }));
        return l;
    });
    m.add(QStringLiteral("size"), [this](const QString &) {
        const auto s = selected();
        const auto one = s ? outputSize(*s) : ProSize();
        const auto choice = [&](const QString &t, const ProSize &z) { return E::tick(t, one == z, [this, z] { editScreen([&](ScreenSpec &x) { fill(x, z); }); }); };
        QList<E> l;
        for (const auto &d : model->outputs->displays()) l.append(choice(QStringLiteral("%1, %2").arg(d.name, text(d.size())), d.size()));
        if (!l.isEmpty()) l.append(E::line());
        return l + QList<E>{choice(QStringLiteral("Full HD, 1920 × 1080"), {1920, 1080}), choice(QStringLiteral("4K, 3840 × 2160"), {3840, 2160}), choice(QStringLiteral("HD, 1280 × 720"), {1280, 720}), choice(QStringLiteral("1920 × 1200"), {1920, 1200}),
                            choice(QStringLiteral("4:3, 1024 × 768"), {1024, 768}), choice(QStringLiteral("Upright, 1080 × 1920"), {1080, 1920}), choice(QStringLiteral("Square, 1080 × 1080"), {1080, 1080})};
    });
    m.add(QStringLiteral("part"), [this](const QString &) {
        const auto s = selected();
        if (!s) return QList<E>();
        const auto now = model->wantsOwnPart == s->id ? DisplayPart::Own : partOf(s->outputs.value(output()).frame).part;
        QList<E> l;
        for (const auto p : {DisplayPart::Full, DisplayPart::Halves, DisplayPart::Quarters, DisplayPart::Thirds, DisplayPart::Own})
            l.append(E::tick(title(p), p == now, [this, p, id = s->id] { if (p == DisplayPart::Own) model->wantsOwnPart = id; else { model->wantsOwnPart.reset(); place(cell(p, 0)); } refresh(); }));
        return l;
    });
    m.add(QStringLiteral("pattern"), [this](const QString &) {
        const auto s = selected();
        if (!s) return QList<E>();
        const auto id = s->id;
        const auto now = model->outputs->pattern(id);
        QList<E> l{E::tick(QStringLiteral("Off"), !now, [this, id] { model->outputs->setPattern(std::nullopt, id); }), E::line()};
        for (const auto p : allPatterns) l.append(E::tick(title(p), now == p, [this, id, p] { model->outputs->setPattern(p, id); }));
        return l;
    });
    m.add(QStringLiteral("stageLayout"), [this](const QString &) {
        const auto s = selected();
        if (!s) return QList<E>();
        const auto *ws = model->context->workspace();
        const auto now = StageValues::layout(s->id, *ws).id;
        QList<E> l;
        for (const auto &x : ws->stageLayouts.items()) l.append(E::tick(x.name, x.id == now, [this, id = x.id] { editScreen([&](ScreenSpec &e) { e.stageLayout = id; }); }));
        return l;
    });
}

} // namespace amvon::setup
