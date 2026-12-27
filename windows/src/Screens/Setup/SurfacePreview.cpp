#include "SurfacePreview.h"
#include "Core/Feature.h"
#include "Core/Workspace.h"
#include "Screens/Outputs/OutputController.h"
#include <private/qquickclipnode_p.h>
#include <private/qquickitem_p.h>

namespace amvon::setup {

SurfacePreview::SurfacePreview(QQuickItem *parent) : QQuickItem(parent)
{
    setClip(true);
    setFlag(ItemHasContents);
    if (auto *c = AppContext::instance()) connect(&c->workspace()->screens, &StoreBase::changed, this, &SurfacePreview::refresh);
    if (auto *o = OutputController::instance()) connect(o, &OutputController::patternsChanged, this, &SurfacePreview::refresh);
}
void SurfacePreview::setScreen(const QString &s)
{
    const QUuid n(s);
    if (n == id) return;
    id = n;
    refresh();
    emit changed();
}
void SurfacePreview::setOutput(int n)
{
    if (n == number) return;
    number = n;
    refresh();
    emit changed();
}
void SurfacePreview::setRadius(double r)
{
    if (r == round) return;
    round = r;
    update();
    emit changed();
}
QSGNode *SurfacePreview::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    if (auto *c = QQuickItemPrivate::get(this)->clipNode(); c && c->radius() != round) { c->setRadius(round); c->update(); }
    return old;
}
void SurfacePreview::componentComplete() { QQuickItem::componentComplete(); refresh(); }
void SurfacePreview::geometryChange(const QRectF &now, const QRectF &before)
{
    QQuickItem::geometryChange(now, before);
    if (surface) surface->setSize(now.size());
}
void SurfacePreview::refresh()
{
    if (!isComponentComplete()) return;
    const auto *c = AppContext::instance();
    const auto s = c ? c->workspace()->screens.find(id) : nullptr;
    const auto parts = s ? regions(*s) : QList<OutputRegion>();
    if (number < 0 || number >= parts.size() || parts[number].index >= s->outputs.size()) { delete surface; surface = nullptr; return; }
    const auto &part = parts[number];
    OutputPlan::Item i;
    i.key = {id, part.index};
    i.title = s->name;
    i.isStage = s->isStage;
    i.region = part.region;
    i.size = s->size;
    i.blend = part.blend;
    i.target = s->outputs[part.index];
    i.target.delayFrames = 0; // a delay shows nothing here and would keep the page drawing
    if (surface) surface->setItem(i);
    else { surface = new OutputSurface(i, this); surface->setSize(size()); }
    if (const auto *o = OutputController::instance()) surface->setPattern(o->pattern(id));
}

} // namespace amvon::setup
