#include "Arrangements.h"

namespace amvon {

Arrangements::Arrangements(SlideList *s, const OnAir *a, Questions *q, Keeper k, QObject *parent) : QObject(parent), slides(s), air(a), questions(q), keeper(std::move(k))
{
    connect(s, &SlideList::changed, this, [this] { emit changed(); emit orderChanged(); });
    connect(a, &OnAir::changed, this, &Arrangements::orderChanged);
}
static QColor colorOf(const std::optional<ProColor> &c) { return c ? c->color() : QColor(Qt::transparent); }
QVariantList Arrangements::orderChips() const
{
    QVariantList r;
    const auto *a = slides->arrangement();
    if (!a) return r;
    const auto &p = slides->document()->content();
    const auto *now = slides->entry(air->currentID());
    int shown = 0;
    for (const auto &g : a->groupIDs()) {
        const int i = order::groupIndex(p, g);
        const bool playing = i >= 0 && now && now->group.occurrence == shown;
        if (i >= 0) ++shown;
        r.append(QVariantMap{{QStringLiteral("name"), i < 0 ? QStringLiteral("Missing group") : p.groups[i].name()}, {QStringLiteral("color"), i < 0 ? QColor(Qt::transparent) : colorOf(p.groups[i].color())}, {QStringLiteral("missing"), i < 0}, {QStringLiteral("playing"), playing}});
    }
    return r;
}
QVariantList Arrangements::groupChips() const
{
    QVariantList r;
    if (const auto *d = slides->document()) for (const auto &g : d->content().groups) r.append(QVariantMap{{QStringLiteral("name"), g.name()}, {QStringLiteral("color"), colorOf(g.color())}});
    return r;
}

// MARK: Choosing and making
void Arrangements::use(const std::optional<QString> &id)
{
    auto *d = slides->document();
    if (!d) return;
    // A playlist entry keeps its own arrangement; the file is changed only when the presentation was opened by itself.
    if (keeper(id, d)) d->setArrangement(id.value_or(QString()));
    else { d->setArrangement(std::nullopt); slides->edit(QStringLiteral("Choose arrangement"), [&](ProPresentation &p) { p.setSelectedArrangementID(id); }); }
}
void Arrangements::add(const QString &name) { QString id; slides->edit(QStringLiteral("New arrangement"), [&](ProPresentation &p) { id = order::addArrangement(p, name); }); if (!id.isEmpty()) use(id); }
void Arrangements::duplicate(const QString &name)
{
    const auto a = id();
    QString made;
    if (a) slides->edit(QStringLiteral("Duplicate arrangement"), [&](ProPresentation &p) { made = order::duplicateArrangement(p, *a, name); });
    if (!made.isEmpty()) use(made);
}
void Arrangements::remove() { const auto a = id(); if (!a) return; use(std::nullopt); slides->edit(QStringLiteral("Delete arrangement"), [&](ProPresentation &p) { order::deleteArrangement(p, *a); }); }
void Arrangements::ask()
{
    if (!slides->document()) return;
    const auto n = slides->document()->content().arrangements.size();
    questions->present(Sheet::ask(QStringLiteral("New arrangement"), n ? QStringLiteral("Arrangement %1").arg(n + 1) : QStringLiteral("Standard"), QStringLiteral("Create"), [this](const QString &name) { add(name); setOpen(true); }));
}

// MARK: Changing the one in use
void Arrangements::edit(const QString &name, const std::function<void(QStringList &)> &f) { if (const auto a = id()) slides->edit(name, [&](ProPresentation &p) { order::changeArrangement(p, *a, f); }); }
void Arrangements::removeGroup(int occurrence)
{
    const auto *a = slides->arrangement();
    if (!a) return;
    const auto groups = a->groupIDs();
    int shown = 0;
    for (int i = 0; i < groups.size(); ++i) if (order::groupIndex(slides->document()->content(), groups[i]) >= 0 && shown++ == occurrence) { removeChip(i); return; }
}
void Arrangements::removeChip(int at) { edit(QStringLiteral("Remove from arrangement"), [at](QStringList &l) { if (at >= 0 && at < l.size()) l.removeAt(at); }); }
void Arrangements::moveChip(int from, int before) { edit(QStringLiteral("Reorder arrangement"), [=](QStringList &l) { order::move(l, {from}, before); }); }
void Arrangements::repeatChip(int at) { edit(QStringLiteral("Repeat group"), [at](QStringList &l) { if (at >= 0 && at < l.size()) { const QString id = l[at]; l.insert(at + 1, id); } }); }
void Arrangements::addChip(int group)
{
    const auto *d = slides->document();
    if (!d || group < 0 || group >= d->content().groups.size()) return;
    const QString id = d->content().groups[group].id();
    edit(QStringLiteral("Add to arrangement"), [&](QStringList &l) { l.append(id); });
}

} // namespace amvon
