#include "MasksPage.h"
#include "Screens/Setup/ScreensModel.h"
#include <QPointer>
#include <cmath>

namespace amvon::setup {

MasksPage::MasksPage(ScreensModel *m) : model(m)
{
    auto *ws = m->context->workspace();
    const auto again = [this] { refresh(); };
    connect(&ws->masks, &StoreBase::changed, this, again);
    connect(&ws->screens, &StoreBase::changed, this, again);
    connect(m->lookController, &LookController::changed, this, again);
    // Chosen from a Look.
    connect(m, &ScreensModel::sectionChanged, this, again);
    addMenus();
    refresh();
}

std::optional<MaskSpec> MasksPage::selected() const
{
    const auto &l = model->context->workspace()->masks;
    if (const auto *m = l.find(model->mask)) return *m;
    return l.items().isEmpty() ? std::nullopt : std::optional(l.items().first());
}
ProSize MasksPage::canvas() const { for (const auto &s : model->context->workspace()->screens.items()) if (!s.isStage) return s.size; return {}; }
QStringList MasksPage::names() const { QStringList l; for (const auto &m : model->context->workspace()->masks.items()) l.append(m.name); return l; }
QString MasksPage::lookName() const { return model->lookController->current().name; }
bool MasksPage::canEditSlide() const { return bool(model->context->editSlide); }
QVariantList MasksPage::shapes() const { QVariantList l; for (const auto s : maskart::allShapes) l.append(QVariantMap{{"value", int(s)}, {"title", maskart::title(s)}, {"symbol", maskart::symbol(s)}}); return l; }

void MasksPage::refresh()
{
    const auto now = selected();
    const auto look = model->lookController->current();
    const auto isUsed = [&](const QUuid &id) {
        const auto in = [&](const LookSpec &l) { return std::any_of(l.screens.begin(), l.screens.end(), [&](const auto &s) { return s.mask == id; }); };
        const auto &saved = model->lookController->presets();
        return in(look) || std::any_of(saved.begin(), saved.end(), in);
    };
    QList<Rows::Row> list, boxes, parts, on;
    for (const auto &m : model->context->workspace()->masks.items()) list.append({text(m.id), {{"id", text(m.id)}, {"name", m.name}, {"selected", now && now->id == m.id}, {"used", isUsed(m.id)}}});
    maskMap.clear();
    partMap.clear();
    picture = {};
    if (now) {
        const auto s = maskart::slide(*now);
        const auto elements = s.elements();
        maskMap = {{"id", text(now->id)}, {"name", now->name}, {"width", s.size().width}, {"height", s.size().height}, {"isEmpty", elements.isEmpty()}};
        picture = QVariant::fromValue(s);
        for (qsizetype i = 0; i < elements.size(); ++i) {
            const auto &e = elements[i];
            const auto f = e.frame();
            const QString id = e.id();
            boxes.append({id, {{"id", id}, {"name", e.name()}, {"x", f.x}, {"y", f.y}, {"width", f.width}, {"height", f.height}, {"note", QString()}}});
            parts.prepend({id, {{"id", id}, {"name", e.name()}}});
            if (id != chosenPart) continue;
            const auto hole = maskart::openingShape(e);
            const auto media = e.fillMedia();
            const auto shape = hole ? hole : maskart::coverShape(e);
            const auto soft = feather(e);
            partMap = {{"id", id}, {"kind", media ? QStringLiteral("Picture") : hole ? QStringLiteral("Opening") : QStringLiteral("Cover")}, {"shape", shape ? int(*shape) : -1}, {"color", e.fillColor().value_or(ProColor::black()).color()}, {"opacity", e.opacity()},
                       {"softEdge", soft.isEnabled ? soft.radius : 0}, {"turn", e.rotation()}, {"x", f.x}, {"y", f.y}, {"width", f.width}, {"height", f.height}, {"isFirst", i == 0}, {"isLast", i + 1 == elements.size()},
                       {"isMissing", media && !model->context->resolve(*media)}};
        }
        for (const auto &s2 : model->context->workspace()->screens.items()) if (!s2.isStage) on.append({text(s2.id), {{"id", text(s2.id)}, {"name", s2.name}, {"on", look.screen(s2.id).mask == now->id}}});
    }
    maskRows.set(list);
    boxRows.set(boxes);
    partRows.set(parts);
    screenRows.set(on);
    emit changed();
}

// MARK: Masks

void MasksPage::choose(const QString &id) { model->mask = QUuid(id); chosenPart.clear(); refresh(); }
void MasksPage::rename(const QString &name) { const QString n = name.trimmed(); const auto m = selected(); if (m && !n.isEmpty()) model->context->workspace()->masks.editItem(m->id, [&](MaskSpec &x) { x.name = n; }); }
void MasksPage::remove(const QString &id) { chosenPart.clear(); const QUuid u(id); model->context->workspace()->masks.edit([&](QList<MaskSpec> &l) { l.removeIf([&](const MaskSpec &m) { return m.id == u; }); }); }
void MasksPage::duplicate(const QString &id)
{
    const auto *m = model->context->workspace()->masks.find(QUuid(id));
    if (!m) return;
    auto c = *m;
    c.id = QUuid::createUuid();
    c.name = ScreensModel::free(c.name + QStringLiteral(" copy"), names());
    chosenPart.clear();
    model->mask = c.id;
    model->context->workspace()->masks.edit([&](QList<MaskSpec> &l) { l.append(c); });
}
void MasksPage::add(const QString &name, const QList<ProElement> &parts)
{
    auto s = maskart::empty(canvas());
    s.setElements(parts);
    MaskSpec m;
    m.name = ScreensModel::free(name, names());
    m.slide = s.raw.encoded();
    chosenPart.clear();
    model->mask = m.id;
    model->context->workspace()->masks.edit([&](QList<MaskSpec> &l) { l.append(m); });
}
void MasksPage::addRound() { const auto s = maskart::starters(canvas()).first(); add(s.name, s.parts); }
void MasksPage::addEmpty() { add(QStringLiteral("Mask"), {}); }
void MasksPage::use(const QString &screen, bool on)
{
    const auto m = selected();
    if (!m) return;
    const QUuid id(screen);
    model->lookController->editLive([&](LookSpec &l) { auto x = l.screen(id); x.mask = on ? std::optional(m->id) : std::nullopt; l.screens.insert(id, x); });
}

// MARK: Parts

void MasksPage::editSlide(const std::function<void(ProSlide &)> &change)
{
    if (const auto m = selected()) model->context->workspace()->masks.editItem(m->id, [&](MaskSpec &x) { auto s = maskart::slide(x); change(s); x.slide = s.raw.encoded(); });
}
void MasksPage::editPart(const QString &id, const std::function<void(ProElement &)> &change)
{
    editSlide([&](ProSlide &s) { auto l = s.elements(); for (auto &e : l) if (e.id() == id) { change(e); s.setElements(l); return; } });
}
void MasksPage::insert(const ProElement &e) { chosenPart = e.id(); editSlide([&](ProSlide &s) { auto l = s.elements(); l.append(e); s.setElements(l); }); }
void MasksPage::choosePart(const QString &id) { if (id == chosenPart) return; chosenPart = id; refresh(); }
void MasksPage::movePart(const QString &id, const QRectF &f) { const auto m = selected(); if (!m) return; const auto size = maskart::slide(*m).size(); editPart(id, [&](ProElement &e) { maskart::resize(e, ProRect::from(f), size); }); }
void MasksPage::removePart(const QString &id) { if (id == chosenPart) chosenPart.clear(); editSlide([&](ProSlide &s) { auto l = s.elements(); l.removeIf([&](const ProElement &e) { return e.id() == id; }); s.setElements(l); }); }
void MasksPage::put(const QString &f, const QVariant &v)
{
    const double d = v.toDouble();
    const auto m = selected();
    if (!m) return;
    const auto size = maskart::slide(*m).size();
    editPart(chosenPart, [&](ProElement &e) {
        auto r = e.frame();
        const auto before = r;
        if (f == u"shape") maskart::reshape(e, maskart::Shape(qBound(0, v.toInt(), 3)), size);
        else if (f == u"color") e.setFillColor(ProColor(v.value<QColor>()));
        else if (f == u"opacity") e.setOpacity(qBound(0.0, d, 1.0));
        else if (f == u"softEdge") { ProFeather x; x.isEnabled = d > 0.005; x.style = ProFeather::Style::Center; x.radius = qBound(0.005, d, 1.0); setFeather(e, x); }
        else if (f == u"turn") e.setRotation(d);
        else if (f == u"x") r.x = d;
        else if (f == u"y") r.y = d;
        else if (f == u"width") r.width = qMax(1.0, d);
        else if (f == u"height") r.height = qMax(1.0, d);
        else qWarning("Amvon: a part of a mask has no value named %s", qPrintable(f));
        if (r != before) maskart::resize(e, r, size);
    });
}
void MasksPage::coverAll() { const auto m = selected(); if (!m) return; const auto s = maskart::slide(*m).size(); editPart(chosenPart, [&](ProElement &e) { maskart::resize(e, {0, 0, s.width, s.height}, s); }); }
void MasksPage::shift(int by)
{
    editSlide([&](ProSlide &s) {
        auto l = s.elements();
        for (qsizetype i = 0; i < l.size(); ++i) if (l[i].id() == chosenPart && i + by >= 0 && i + by < l.size()) { l.swapItemsAt(i, i + by); s.setElements(l); return; }
    });
}
void MasksPage::addPicture(const QUrl &file)
{
    const auto m = selected();
    if (!m || !file.isLocalFile()) return;
    QString error;
    const auto home = model->context->workspace()->home(file.toLocalFile(), false, &error);
    const auto e = home ? maskart::picture(*home, maskart::slide(*m).size()) : std::nullopt;
    if (e) insert(*e);
    else emit failed(QStringLiteral("The picture was not added"), error.isEmpty() ? QStringLiteral("Amvon cannot read this file.") : error);
}
void MasksPage::openInEditor()
{
    const auto m = selected();
    if (!m || !model->context->editSlide) return;
    QPointer<Workspace> ws(model->context->workspace());
    model->context->editSlide(m->name, maskart::slide(*m), [ws, id = m->id](const ProSlide &s) { if (ws) ws->masks.editItem(id, [&](MaskSpec &x) { x.slide = s.raw.encoded(); }); });
}

// MARK: Menus

void MasksPage::addMenus()
{
    using E = MenuEntry;
    auto &m = model->menus;
    m.add(QStringLiteral("newMask"), [this](const QString &) {
        QList<E> l{E::item(QStringLiteral("Empty"), [this] { addEmpty(); }), E::line()};
        for (const auto &s : maskart::starters(canvas())) l.append(E::item(s.name, [this, s] { add(s.name, s.parts); }));
        return l;
    });
    m.add(QStringLiteral("mask"), [this](const QString &id) {
        const auto *x = model->context->workspace()->masks.find(QUuid(id));
        if (!x) return QList<E>();
        return QList<E>{E::item(QStringLiteral("Duplicate"), [this, id] { duplicate(id); }), E::line(), E::danger(QStringLiteral("Delete…"), [this, id, name = x->name] { emit askDelete(id, name); })};
    });
    m.add(QStringLiteral("newPart"), [this](const QString &) {
        const auto now = selected();
        const auto s = now ? maskart::slide(*now).size() : ProSize();
        const ProRect middle{std::round(s.width * 0.3), std::round(s.height * 0.25), std::round(s.width * 0.4), std::round(s.height * 0.5)};
        QList<E> l{E::heading(QStringLiteral("Cover"))};
        for (const auto k : maskart::allShapes) l.append(E::item(maskart::title(k), [=, this] { insert(maskart::cover(k, middle)); }));
        l.append(E::heading(QStringLiteral("Opening")));
        for (const auto k : maskart::allShapes) l.append(E::item(maskart::title(k), [=, this] { insert(maskart::opening(k, middle, s)); }));
        return l + QList<E>{E::line(), E::item(QStringLiteral("Picture…"), [this] { emit askPicture(); })};
    });
}

} // namespace amvon::setup
