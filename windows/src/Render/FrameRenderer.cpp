#include "FrameRenderer.h"
#include "OutputNodes.h"
#include <QQuickRenderControl>
#include <QQuickRenderTarget>
#include <QQuickWindow>
#include <rhi/qrhi.h>

namespace amvon {

struct FrameRenderer::Private {
    QSize size;
    QQuickRenderControl control;
    std::unique_ptr<QQuickWindow> window;
    std::unique_ptr<QRhiTexture> texture;
    std::unique_ptr<QRhiRenderBuffer> depth;
    std::unique_ptr<QRhiTextureRenderTarget> target;
    std::unique_ptr<QRhiRenderPassDescriptor> pass;
    bool isReady = false;
};
FrameRenderer::FrameRenderer(const QSize &pixels) : d(std::make_unique<Private>())
{
    d->size = pixels.expandedTo(QSize(1, 1));
    d->window = std::make_unique<QQuickWindow>(&d->control);
    d->window->setColor(Qt::transparent);
    d->window->setGeometry(QRect({0, 0}, d->size));
    d->window->contentItem()->setSize(d->size);
    if (!d->control.initialize()) return;
    auto *rhi = d->window->rhi();
    if (!rhi) return;
    d->texture.reset(rhi->newTexture(QRhiTexture::RGBA8, d->size, 1, QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource));
    d->depth.reset(rhi->newRenderBuffer(QRhiRenderBuffer::DepthStencil, d->size, 1));
    if (!d->texture->create() || !d->depth->create()) return;
    d->target.reset(rhi->newTextureRenderTarget({QRhiColorAttachment(d->texture.get()), d->depth.get()}));
    d->pass.reset(d->target->newCompatibleRenderPassDescriptor());
    d->target->setRenderPassDescriptor(d->pass.get());
    if (!d->target->create()) return;
    d->window->setRenderTarget(QQuickRenderTarget::fromRhiRenderTarget(d->target.get()));
    d->isReady = true;
}
FrameRenderer::~FrameRenderer()
{
    // Items first: what they left in the scene graph goes with the window.
    d->control.invalidate();
    d->target.reset(); d->pass.reset(); d->depth.reset(); d->texture.reset();
}
bool FrameRenderer::isReady() const { return d->isReady; }
QQuickItem *FrameRenderer::root() const { return d->window->contentItem(); }
QQuickWindow *FrameRenderer::window() const { return d->window.get(); }
QImage FrameRenderer::image(double time)
{
    if (!d->isReady) return {};
    if (auto *s = Stagehand::of(d->window.get())) s->setTime(time);
    d->control.polishItems();
    d->control.beginFrame();
    d->control.sync();
    d->control.render();
    QRhiReadbackResult r;
    auto *batch = d->window->rhi()->nextResourceUpdateBatch();
    batch->readBackTexture(QRhiReadbackDescription(d->texture.get()), &r);
    d->control.commandBuffer()->resourceUpdate(batch);
    d->control.endFrame();
    if (r.data.isEmpty()) return {};
    const QImage i(reinterpret_cast<const uchar *>(r.data.constData()), r.pixelSize.width(), r.pixelSize.height(), QImage::Format_RGBA8888_Premultiplied);
    return d->window->rhi()->isYUpInFramebuffer() ? i.flipped() : i.copy();
}

} // namespace amvon
