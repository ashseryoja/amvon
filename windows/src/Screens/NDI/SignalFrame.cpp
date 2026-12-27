#include "SignalFrame.h"
#include <QFile>

namespace amvon {

static QShader shader(const char *name) { QFile f(QStringLiteral(":/amvon/screens/") + QLatin1String(name)); return f.open(QIODevice::ReadOnly) ? QShader::fromSerialized(f.readAll()) : QShader(); }

std::unique_ptr<SignalConverter> SignalConverter::make(QRhi *rhi, QRhiTexture *t, NDISignal::Alpha alpha)
{
    std::unique_ptr<SignalConverter> c(new SignalConverter);
    c->rhi = rhi; c->size = t->pixelSize(); c->hasAlpha = alpha != NDISignal::Alpha::None;
    c->settings[0] = float(c->size.width()); c->settings[1] = float(c->size.height());
    c->settings[2] = alpha == NDISignal::Alpha::Straight ? 1.f : 0.f;
    c->settings[3] = rhi->isYUpInFramebuffer() ? 1.f : 0.f;
    const QSize s(c->size.width() / 2, c->size.height() + (c->hasAlpha ? (c->size.height() + 1) / 2 : 0));
    c->out.reset(rhi->newTexture(QRhiTexture::RGBA8, s, 1, QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource));
    if (!c->out->create()) return nullptr;
    c->target.reset(rhi->newTextureRenderTarget({QRhiColorAttachment(c->out.get())}));
    c->pass.reset(c->target->newCompatibleRenderPassDescriptor());
    c->target->setRenderPassDescriptor(c->pass.get());
    c->corners.reset(rhi->newBuffer(QRhiBuffer::Immutable, QRhiBuffer::VertexBuffer, 8 * sizeof(float)));
    c->numbers.reset(rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, sizeof c->settings));
    c->sampler.reset(rhi->newSampler(QRhiSampler::Nearest, QRhiSampler::Nearest, QRhiSampler::None, QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge));
    if (!c->target->create() || !c->corners->create() || !c->numbers->create() || !c->sampler->create()) return nullptr;
    c->bindings.reset(rhi->newShaderResourceBindings());
    c->bindings->setBindings({QRhiShaderResourceBinding::uniformBuffer(0, QRhiShaderResourceBinding::FragmentStage, c->numbers.get()), QRhiShaderResourceBinding::sampledTexture(1, QRhiShaderResourceBinding::FragmentStage, t, c->sampler.get())});
    if (!c->bindings->create()) return nullptr;
    const QShader v = shader("signal.vert.qsb"), f = shader("signal.frag.qsb");
    if (!v.isValid() || !f.isValid()) return nullptr;
    c->pipeline.reset(rhi->newGraphicsPipeline());
    c->pipeline->setTopology(QRhiGraphicsPipeline::TriangleStrip);
    c->pipeline->setShaderStages({{QRhiShaderStage::Vertex, v}, {QRhiShaderStage::Fragment, f}});
    QRhiVertexInputLayout l;
    l.setBindings({QRhiVertexInputBinding(2 * sizeof(float))});
    l.setAttributes({QRhiVertexInputAttribute(0, 0, QRhiVertexInputAttribute::Float2, 0)});
    c->pipeline->setVertexInputLayout(l);
    c->pipeline->setShaderResourceBindings(c->bindings.get());
    c->pipeline->setRenderPassDescriptor(c->pass.get());
    return c->pipeline->create() ? std::move(c) : nullptr;
}
std::shared_ptr<SignalFrame> SignalConverter::convert(QRhiCommandBuffer *cb)
{
    std::shared_ptr<SignalFrame> f;
    for (const auto &p : pool) if (p.use_count() == 1) { f = p; break; }
    if (!f) {
        // Enough for the longest delay; more would mean the receiver's side is stuck.
        if (pool.size() >= 70) return nullptr;
        f = std::make_shared<SignalFrame>();
        f->size = size; f->hasAlpha = hasAlpha;
        pool.push_back(f);
    }
    auto *before = rhi->nextResourceUpdateBatch();
    if (!isFilled) {
        isFilled = true;
        static const float at[]{-1, -1, 1, -1, -1, 1, 1, 1};
        before->uploadStaticBuffer(corners.get(), at);
        before->updateDynamicBuffer(numbers.get(), 0, sizeof settings, settings);
    }
    cb->beginPass(target.get(), Qt::black, {1.0f, 0}, before);
    cb->setGraphicsPipeline(pipeline.get());
    cb->setViewport(QRhiViewport(0, 0, float(out->pixelSize().width()), float(out->pixelSize().height())));
    cb->setShaderResources();
    const QRhiCommandBuffer::VertexInput v(corners.get(), 0);
    cb->setVertexInput(0, 1, &v);
    cb->draw(4);
    auto *after = rhi->nextResourceUpdateBatch();
    after->readBackTexture(QRhiReadbackDescription(out.get()), &f->result);
    cb->endPass(after);
    return f;
}

} // namespace amvon
