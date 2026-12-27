#include "Items.h"
#include <QPainter>
#include <QPointer>
#include <QQuickWindow>
#include <QSGImageNode>
#include <QThreadPool>

namespace amvon {

// First version: completed by the owners of Render.
SlideThumbnail::SlideThumbnail(QQuickItem *parent) : QQuickItem(parent) { setFlag(ItemHasContents); connect(this, &SlideThumbnail::slideChanged, this, &SlideThumbnail::request); }
SlideThumbnail::~SlideThumbnail() = default;
void SlideThumbnail::setSlide(const QVariant &v) { const auto s = v.value<ProSlide>(); if (s == current) return; current = s; emit slideChanged(); }
void SlideThumbnail::geometryChange(const QRectF &now, const QRectF &before) { QQuickItem::geometryChange(now, before); if (now.size() != before.size()) request(); update(); }
void SlideThumbnail::request()
{
    if (isWaiting) return;
    isWaiting = true;
    QMetaObject::invokeMethod(this, [this] {
        isWaiting = false;
        const double k = window() ? window()->effectiveDevicePixelRatio() : 1;
        const QSize px = (size() * k).toSize();
        if (px.isEmpty() || current.raw.isEmpty()) return;
        QPointer<SlideThumbnail> me(this);
        QThreadPool::globalInstance()->start([me, px, slide = current, n = ++generation] {
            const auto i = SlideRenderer().draw(slide, px);
            QMetaObject::invokeMethod(qApp, [me, i, n] { if (me && me->generation == n) { me->picture = i; me->isNew = true; me->update(); } });
        });
    }, Qt::QueuedConnection);
}
QSGNode *SlideThumbnail::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    auto *n = static_cast<QSGImageNode *>(old);
    if (picture.isNull()) { delete n; return nullptr; }
    if (!n) { n = window()->createImageNode(); n->setOwnsTexture(true); n->setFiltering(QSGTexture::Linear); isNew = true; }
    if (isNew) { n->setTexture(window()->createTextureFromImage(picture)); isNew = false; }
    n->setRect(boundingRect());
    return n;
}

struct OutputView::Private { QUuid screen; SlideThumbnail *slide = nullptr; std::optional<LookSpec> look; std::optional<StageLayoutSpec> layout; bool isKey = false; };
OutputView::OutputView(QQuickItem *parent) : QQuickItem(parent), d(std::make_unique<Private>())
{
    d->slide = new SlideThumbnail(this);
    if (auto *c = AppContext::instance()) connect(c->live(), &LiveState::settled, this, [this] { refresh(true); });
}
OutputView::~OutputView() = default;
QUuid OutputView::screen() const { return d->screen; }
void OutputView::setScreen(const QUuid &id) { if (id == d->screen) return; d->screen = id; emit screenChanged(); refresh(); }
void OutputView::setLook(const std::optional<LookSpec> &l) { d->look = l; refresh(); }
void OutputView::setLayout(const std::optional<StageLayoutSpec> &l) { d->layout = l; refresh(); }
void OutputView::setKey(bool v) { d->isKey = v; refresh(); }
void OutputView::refresh(bool) { const auto s = AppContext::instance() ? AppContext::instance()->live()->slide() : std::nullopt; d->slide->setSlide(QVariant::fromValue(s ? s->slide : ProSlide())); d->slide->setVisible(s.has_value()); }
bool OutputView::isMoving() const { return false; }
void OutputView::geometryChange(const QRectF &now, const QRectF &before) { QQuickItem::geometryChange(now, before); d->slide->setSize(now.size()); }

} // namespace amvon
