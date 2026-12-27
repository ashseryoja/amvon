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

} // namespace amvon
