#include "OptionsModel.h"

namespace amvon {

OptionsModel::OptionsModel(AppContext *c, QObject *parent) : QObject(parent), context(c), store(*c->workspace(), QStringLiteral("show"), {ShowOptions()})
{
    if (store.items().isEmpty()) store.set({ShowOptions()});
    context->live()->setSlideTransition(now().transition);
    connect(&c->workspace()->screens, &StoreBase::changed, this, &OptionsModel::screensChanged);
    connect(&store, &StoreBase::replaced, this, [this] {
        if (store.items().isEmpty()) store.set({ShowOptions()});
        context->live()->setSlideTransition(now().transition);
        emit changed();
    });
}
void OptionsModel::put(const ShowOptions &o)
{
    auto old = now();
    if (o == old) return;
    store.set({o});
    // What the sidebar remembers concerns nobody else.
    old.source = o.source;
    old.closedFolders = o.closedFolders;
    if (o == old) return;
    if (o.transition != old.transition) context->live()->setSlideTransition(o.transition);
    emit changed();
    if (o.previewScreen != old.previewScreen) emit screensChanged();
    if (o.usesTheme != old.usesTheme || o.previewScreen != old.previewScreen) emit styleWanted();
    if (o.showsMedia != old.showsMedia) emit mediaWanted();
}
std::optional<QUuid> OptionsModel::previewScreen() const
{
    std::optional<QUuid> first;
    for (const auto &s : context->workspace()->screens.items()) { if (s.isStage) continue; if (s.id == now().previewScreen) return s.id; if (!first) first = s.id; }
    return first;
}
static QVariantMap screenMap(const ScreenSpec &s) { return {{QStringLiteral("id"), text(s.id)}, {QStringLiteral("name"), s.name}, {QStringLiteral("aspect"), s.size.width / qMax(1.0, s.size.height)}}; }
QVariantList OptionsModel::screenList() const { QVariantList r; for (const auto &s : context->workspace()->screens.items()) if (!s.isStage) r.append(screenMap(s)); return r; }
QVariantMap OptionsModel::screen() const { const auto id = previewScreen(); const auto *s = id ? context->workspace()->screens.find(*id) : nullptr; return s ? screenMap(*s) : QVariantMap(); }

} // namespace amvon
