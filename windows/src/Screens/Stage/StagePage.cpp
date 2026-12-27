#include "StagePage.h"
#include "Render/LiveValues.h"
#include "Screens/Setup/ScreensModel.h"
#include <cmath>

namespace amvon::setup {

using Content = StageLayoutSpec::Content;
using Type = Content::Type;
using Box = StageLayoutSpec::Box;

static Content content(Type t) { Content c; c.type = t; return c; }
QString contentTitle(const Content &c, const Workspace &ws)
{
    switch (c.type) {
    case Type::Text: return c.text.isEmpty() ? QStringLiteral("Text") : QStringLiteral("Text: %1").arg(c.text);
    case Type::CurrentSlideText: return QStringLiteral("Words now");
    case Type::NextSlideText: return QStringLiteral("Words next");
    case Type::CurrentSlideImage: return QStringLiteral("Slide now");
    case Type::NextSlideImage: return QStringLiteral("Slide next");
    case Type::CurrentNotes: return QStringLiteral("Notes now");
    case Type::NextNotes: return QStringLiteral("Notes next");
    case Type::Clock: return QStringLiteral("Clock");
    case Type::Timer: { const auto *t = ws.timers.find(c.id); return QStringLiteral("Timer: %1").arg(t ? t->name : QStringLiteral("missing")); }
    case Type::VideoCountdown: return QStringLiteral("Video time left");
    case Type::AudioCountdown: return QStringLiteral("Audio time left");
    case Type::StageMessage: return QStringLiteral("Stage message");
    case Type::ScreenPreview: { const auto *s = ws.screens.find(c.id); return QStringLiteral("Screen: %1").arg(s ? s->name : QStringLiteral("missing")); }
    case Type::GroupName: return QStringLiteral("Group name");
    case Type::SlideCount: return QStringLiteral("Slide number");
    case Type::PresentationName: return QStringLiteral("Presentation name");
    case Type::ChordChart: return QStringLiteral("Chord chart");
    case Type::Timecode: return QStringLiteral("Timecode");
    case Type::CaptureStatus: return QStringLiteral("Recording status");
    }
    return {};
}
bool showsWords(const Content &c) { return c.type != Type::CurrentSlideImage && c.type != Type::NextSlideImage && c.type != Type::ScreenPreview && c.type != Type::ChordChart; }
TextFit fitOf(const Box &b)
{
    TextFit f;
    f.fills = b.fitsText;
    f.size = b.size;
    if (f.fills) { if (!b.growsText.value_or(false)) f.largest = b.size; f.smallest = b.smallest; }
    return f;
}
void putFit(Box &b, const TextFit &f)
{
    b.fitsText = f.fills;
    b.size = f.fills ? f.largest.value_or(f.smallest.value_or(f.size)) : f.size;
    b.growsText = f.fills && !f.largest ? std::optional(true) : std::nullopt;
    b.smallest = f.fills ? f.smallest : std::nullopt;
}
QStringList StagePage::families() { return fontbook::families(); }

StagePage::StagePage(ScreensModel *m) : model(m)
{
    auto *ws = m->context->workspace();
    const auto again = [this] { refresh(); };
    connect(&ws->stageLayouts, &StoreBase::changed, this, again);
    connect(&ws->screens, &StoreBase::changed, this, again);
    connect(&ws->timers, &StoreBase::changed, this, again);
    connect(m, &ScreensModel::sectionChanged, this, again);
    connect(this, &StagePage::activeChanged, this, again);
    connect(m->context->live(), &LiveState::settled, this, [this] { if (isActive) refresh(); });
    addMenus();
    refresh();
}

std::optional<StageLayoutSpec> StagePage::selected() const
{
    const auto &l = model->context->workspace()->stageLayouts;
    if (const auto *x = l.find(model->layout)) return *x;
    return l.items().isEmpty() ? std::nullopt : std::optional(l.items().first());
}
static bool isEmpty(const StageValues::Value &v) { return v.kind == StageValues::Value::Kind::Nothing || (v.kind == StageValues::Value::Kind::Text && v.text.isEmpty()); }

void StagePage::refresh()
{
    const auto &ws = *model->context->workspace();
    const auto now = selected();
    QHash<QUuid, QUuid> uses;
    for (const auto &s : ws.screens.items()) if (s.isStage) uses.insert(s.id, StageValues::layout(s.id, ws).id);
    QList<Rows::Row> layouts, boxes, screens;
    for (const auto &l : ws.stageLayouts.items()) {
        QStringList on;
        for (const auto &s : ws.screens.items()) if (s.isStage && uses.value(s.id) == l.id) on.append(s.name);
        layouts.append({text(l.id), {{"id", text(l.id)}, {"name", l.name}, {"selected", now && now->id == l.id}, {"shownOn", on.join(QStringLiteral(", "))}}});
    }
    for (const auto &s : ws.screens.items()) if (s.isStage) screens.append({text(s.id), {{"id", text(s.id)}, {"name", s.name}, {"on", now && uses.value(s.id) == now->id}}});
    layoutMap.clear();
    boxMap.clear();
    picture = {};
    if (now) {
        layoutMap = {{"id", text(now->id)}, {"name", now->name}, {"width", now->size.width}, {"height", now->size.height}, {"background", now->background.color()}, {"isEmpty", now->boxes.isEmpty()}};
        picture = QVariant::fromValue(*now);
        const StageValues values(model->context);
        for (qsizetype i = 0; i < now->boxes.size(); ++i) {
            const auto &b = now->boxes[i];
            const QString id = text(b.id), name = contentTitle(b.content, ws);
            const auto &f = b.frame;
            if (b.content.type != Type::StageMessage) boxes.append({id, {{"id", id}, {"name", name}, {"x", f.x}, {"y", f.y}, {"width", f.width}, {"height", f.height}, {"note", isEmpty(values.value(b.content)) ? name : QString()}}});
            if (b.id != chosenBox) continue;
            const auto fit = fitOf(b);
            const QString family = fontbook::familyOf(b.font);
            QVariantList faces;
            QString face;
            for (const auto &x : fontbook::faces(family)) { faces.append(QVariantMap{{"title", x.title}, {"value", x.name}}); if (x.name == b.font || family + u' ' + x.title == b.font) face = x.name; }
            const auto limit = [](const std::optional<double> &v) { return v.value_or(std::nan("")); };
            boxMap = {{"id", id}, {"title", name}, {"isTyped", b.content.type == Type::Text}, {"text", b.content.text}, {"showsWords", showsWords(b.content)}, {"family", family.isEmpty() ? b.font : family}, {"face", face}, {"faces", faces},
                      {"fills", fit.fills}, {"size", fit.size}, {"smallest", limit(fit.smallest)}, {"largest", limit(fit.largest)}, {"color", b.color.color()}, {"alignment", b.alignment},
                      {"x", f.x}, {"y", f.y}, {"width", f.width}, {"height", f.height}, {"isFirst", i == 0}, {"isLast", i + 1 == now->boxes.size()}};
        }
    }
    layoutRows.set(layouts);
    boxRows.set(boxes);
    screenRows.set(screens);
    emit changed();
}

// MARK: Layouts

void StagePage::choose(const QString &id) { model->layout = QUuid(id); chosenBox = {}; refresh(); }
void StagePage::remove(const QString &id) { const QUuid u(id); chosenBox = {}; model->context->workspace()->stageLayouts.edit([&](QList<StageLayoutSpec> &l) { l.removeIf([&](const StageLayoutSpec &x) { return x.id == u; }); }); }
void StagePage::addBuiltIn() { model->context->workspace()->stageLayouts.set(StageValues::builtIn()); }
void StagePage::add(StageLayoutSpec l)
{
    auto *ws = model->context->workspace();
    QStringList names;
    for (const auto &x : ws->stageLayouts.items()) names.append(x.name);
    l.id = QUuid::createUuid();
    l.name = ScreensModel::free(l.name, names);
    for (auto &b : l.boxes) b.id = QUuid::createUuid();
    if (l.boxes.isEmpty()) for (const auto &s : ws->screens.items()) if (s.isStage) { l.size = s.size; break; }
    chosenBox = {};
    model->layout = l.id;
    ws->stageLayouts.edit([&](QList<StageLayoutSpec> &all) { all.append(l); });
}
void StagePage::duplicate(const QUuid &id) { if (const auto *l = model->context->workspace()->stageLayouts.find(id)) { auto c = *l; c.name += QStringLiteral(" copy"); add(c); } }
void StagePage::editLayout(const std::function<void(StageLayoutSpec &)> &change) { if (const auto l = selected()) model->context->workspace()->stageLayouts.editItem(l->id, change); }
void StagePage::put(const QString &f, const QVariant &v)
{
    const QString words = v.toString().trimmed();
    editLayout([&](StageLayoutSpec &l) {
        if (f == u"name") { if (!words.isEmpty()) l.name = words; }
        else if (f == u"width") l.size.width = qBound(16.0, v.toDouble(), 16384.0);
        else if (f == u"height") l.size.height = qBound(16.0, v.toDouble(), 16384.0);
        else if (f == u"background") l.background = ProColor(v.value<QColor>());
        else qWarning("Amvon: a stage layout has no value named %s", qPrintable(f));
    });
}
void StagePage::assign(const QString &screen) { if (const auto l = selected()) model->context->commands()->run(Command::stageLayout(QUuid(screen), l->id)); }

// MARK: Boxes

void StagePage::editBox(const QUuid &id, const std::function<void(Box &)> &change) { editLayout([&](StageLayoutSpec &l) { for (auto &b : l.boxes) if (b.id == id) change(b); }); }
void StagePage::chooseBox(const QString &id) { const QUuid u(id); if (u == chosenBox) return; chosenBox = u; refresh(); }
void StagePage::moveBox(const QString &id, const QRectF &f) { editBox(QUuid(id), [&](Box &b) { b.frame = ProRect::from(f); }); }
void StagePage::removeBox(const QString &id) { const QUuid u(id); if (u == chosenBox) chosenBox = {}; editLayout([&](StageLayoutSpec &l) { l.boxes.removeIf([&](const Box &b) { return b.id == u; }); }); }
void StagePage::duplicateBox()
{
    const auto old = chosenBox;
    chosenBox = QUuid::createUuid();
    editLayout([&](StageLayoutSpec &l) {
        for (const auto &x : std::as_const(l.boxes)) if (x.id == old) { auto b = x; b.id = chosenBox; b.frame.x += 40; b.frame.y += 40; l.boxes.append(b); return; }
    });
}
void StagePage::shiftBox(int by) { editLayout([&](StageLayoutSpec &l) { for (qsizetype i = 0; i < l.boxes.size(); ++i) if (l.boxes[i].id == chosenBox && i + by >= 0 && i + by < l.boxes.size()) { l.boxes.swapItemsAt(i, i + by); return; } }); }
void StagePage::insert(const Content &c)
{
    chosenBox = QUuid::createUuid();
    editLayout([&](StageLayoutSpec &l) {
        const auto s = l.size;
        Box b;
        b.id = chosenBox;
        b.content = c;
        b.frame = {std::round(s.width * 0.25), std::round(s.height * 0.35), std::round(s.width * 0.5), std::round(showsWords(c) ? s.height * 0.2 : s.width * 0.5 * 9 / 16)};
        b.size = std::round(s.height * 0.08);
        l.boxes.append(b);
    });
}
void StagePage::putBox(const QString &f, const QVariant &v)
{
    const double d = v.toDouble();
    const auto fit = [&](const std::function<void(TextFit &)> &change) { editBox(chosenBox, [&](Box &b) { auto x = fitOf(b); change(x); putFit(b, x); }); };
    const auto limit = std::isnan(d) ? std::nullopt : std::optional(qBound(1.0, d, 2000.0));
    if (f == u"fills") fit([&](TextFit &x) { x.fills = v.toBool(); });
    else if (f == u"size") fit([&](TextFit &x) { if (limit) { x.size = *limit; x.fills = false; } });
    else if (f == u"smallest") fit([&](TextFit &x) { x.setSmallest(limit); });
    else if (f == u"largest") fit([&](TextFit &x) { x.setLargest(limit); });
    else editBox(chosenBox, [&](Box &b) {
        if (f == u"text") { if (b.content.type == Type::Text) b.content.text = v.toString(); }
        else if (f == u"family") { const auto faces = fontbook::faces(v.toString()); b.font = v.toString(); for (const auto &x : faces) if (b.font == v.toString() || x.title == u"Regular") b.font = x.name; }
        else if (f == u"face") b.font = v.toString();
        else if (f == u"color") b.color = ProColor(v.value<QColor>());
        else if (f == u"alignment") b.alignment = v.toInt();
        else if (f == u"x") b.frame.x = d;
        else if (f == u"y") b.frame.y = d;
        else if (f == u"width") b.frame.width = qMax(1.0, d);
        else if (f == u"height") b.frame.height = qMax(1.0, d);
        else qWarning("Amvon: a box has no value named %s", qPrintable(f));
    });
}

// MARK: Menus

/// Everything a box can show.
QList<MenuEntry> StagePage::contentMenu(const std::optional<Content> &now, const std::function<void(const Content &)> &pick) const
{
    using E = MenuEntry;
    const auto &ws = *model->context->workspace();
    QList<E> l;
    const auto item = [&](const Content &c) { const auto t = contentTitle(c, ws); l.append(now ? E::tick(t, *now == c, [pick, c] { pick(c); }) : E::item(t, [pick, c] { pick(c); })); };
    const auto with = [](Type t, const QUuid &id) { auto c = content(t); c.id = id; return c; };
    l.append(E::heading(QStringLiteral("Slides")));
    for (const auto t : {Type::CurrentSlideText, Type::NextSlideText, Type::CurrentSlideImage, Type::NextSlideImage, Type::CurrentNotes, Type::NextNotes}) item(content(t));
    l.append(E::heading(QStringLiteral("About the song")));
    for (const auto t : {Type::GroupName, Type::SlideCount, Type::PresentationName, Type::ChordChart}) item(content(t));
    l.append(E::heading(QStringLiteral("Time")));
    for (const auto t : {Type::Clock, Type::VideoCountdown, Type::AudioCountdown, Type::Timecode}) item(content(t));
    for (const auto &t : ws.timers.items()) item(with(Type::Timer, t.id));
    l.append(E::heading(QStringLiteral("Other")));
    item(content(Type::CaptureStatus));
    for (const auto &s : ws.screens.items()) if (!s.isStage) item(with(Type::ScreenPreview, s.id));
    if (now && now->type == Type::Text) item(*now);
    else l.append(E::item(QStringLiteral("Typed text"), [pick] { auto c = content(Type::Text); c.text = QStringLiteral("Text"); pick(c); }));
    return l;
}
void StagePage::addMenus()
{
    using E = MenuEntry;
    auto &m = model->menus;
    m.add(QStringLiteral("newLayout"), [this](const QString &) {
        StageLayoutSpec blank;
        blank.name = QStringLiteral("Layout");
        QList<E> l{E::item(QStringLiteral("Empty"), [this, blank] { add(blank); }), E::heading(QStringLiteral("Start from"))};
        for (const auto &x : StageValues::builtIn()) l.append(E::item(x.name, [this, x] { add(x); }));
        return l;
    });
    m.add(QStringLiteral("layout"), [this](const QString &id) {
        const QUuid u(id);
        const auto &all = model->context->workspace()->stageLayouts;
        const auto i = all.indexOf(u);
        if (i < 0) return QList<E>();
        const auto move = [this, u](int by) { moveItem<StageLayoutSpec>(model->context->workspace()->stageLayouts, u, by); };
        return QList<E>{E::item(QStringLiteral("Duplicate"), [this, u] { duplicate(u); }), E::item(QStringLiteral("Move up"), [move] { move(-1); }, i > 0), E::item(QStringLiteral("Move down"), [move] { move(1); }, i + 1 < all.items().size()), E::line(),
                        E::danger(QStringLiteral("Delete…"), [this, id, name = all.items()[i].name] { emit askDelete(id, name); })};
    });
    m.add(QStringLiteral("layoutMore"), [this](const QString &) {
        const auto l = selected();
        if (!l) return QList<E>();
        return QList<E>{E::item(QStringLiteral("Duplicate layout"), [this, id = l->id] { duplicate(id); }), E::line(), E::danger(QStringLiteral("Delete layout…"), [this, l] { emit askDelete(text(l->id), l->name); })};
    });
    m.add(QStringLiteral("newBox"), [this](const QString &) { return contentMenu(std::nullopt, [this](const Content &c) { insert(c); }); });
    m.add(QStringLiteral("boxContent"), [this](const QString &) {
        const auto l = selected();
        if (l) for (const auto &b : l->boxes) if (b.id == chosenBox) return contentMenu(b.content, [this, id = b.id](const Content &c) { editBox(id, [&](Box &x) { x.content = c; }); });
        return QList<E>();
    });
    m.add(QStringLiteral("boxFace"), [this](const QString &) {
        QList<E> l;
        const auto now = boxMap.value(QStringLiteral("face")).toString();
        for (const auto &f : boxMap.value(QStringLiteral("faces")).toList()) { const auto x = f.toMap(); const auto name = x.value(QStringLiteral("value")).toString(); l.append(E::tick(x.value(QStringLiteral("title")).toString(), name == now, [this, name] { putBox(QStringLiteral("face"), name); })); }
        return l;
    });
}

} // namespace amvon::setup
