#include "FilmCanvas.h"
#include "Render/OutputNodes.h"
#include "Sound.h"
#include <QAbstractVideoBuffer>
#include <QCoreApplication>
#include <QFile>
#include <QQuickItem>
#include <QQuickRenderControl>
#include <QQuickRenderTarget>
#include <QQuickWindow>
#include <QThread>
#include <QVideoFrameFormat>
#include <rhi/qrhi.h>

namespace amvon {

/// What players take for a picture of the old television, with its table of colours.
static bool isSmall(const QSize &pixels) { return pixels.height() <= 576; }

namespace {
/// Brightness and colour in one piece of memory, as it came from the graphics chip.
class FilmPicture : public QAbstractVideoBuffer {
public:
    FilmPicture(QByteArray b, const QVideoFrameFormat &f, int perLine) : bytes(std::move(b)), form(f), line(perLine) {}
    MapData map(QVideoFrame::MapMode) override
    {
        const int h = form.frameHeight();
        MapData m;
        m.planeCount = 2;
        m.bytesPerLine[0] = m.bytesPerLine[1] = line;
        m.data[0] = reinterpret_cast<uchar *>(bytes.data()); m.dataSize[0] = line * h;
        m.data[1] = m.data[0] + line * h; m.dataSize[1] = line * (h / 2);
        return m;
    }
    QVideoFrameFormat format() const override { return form; }
private:
    QByteArray bytes;
    QVideoFrameFormat form;
    int line;
};
QShader shader(const char *name) { QFile f(QStringLiteral(":/amvon/mediaaudio/") + QLatin1String(name)); return f.open(QIODevice::ReadOnly) ? QShader::fromSerialized(f.readAll()) : QShader(); }
}

struct FilmCanvas::Private : QThread {
    FilmCanvas *owner = nullptr;
    QSize size;
    int rate = 30;
    Taker taker;
    QQuickRenderControl control;
    std::unique_ptr<QQuickWindow> window;
    Stagehand *stage = nullptr;

    // The drawing thread's own.
    std::unique_ptr<QRhiTexture> texture, out;
    std::unique_ptr<QRhiRenderBuffer> depth;
    std::unique_ptr<QRhiTextureRenderTarget> target, outTarget;
    std::unique_ptr<QRhiRenderPassDescriptor> pass, outPass;
    std::unique_ptr<QRhiBuffer> corners, numbers;
    std::unique_ptr<QRhiSampler> sampler;
    std::unique_ptr<QRhiShaderResourceBindings> bindings;
    std::unique_ptr<QRhiGraphicsPipeline> pipeline;
    QVideoFrameFormat form;
    bool isFilled = false, hasScene = false;
    qint64 last = -1;

    // Between the threads.
    std::mutex lock;
    std::condition_variable news;
    bool isOver = false, isPlaced = false, isWaiting = false, isAsked = false, isPrepared = false;
    double begin = -1;
    std::atomic<bool> needsSync{true}, stops{false};
    std::atomic<int> lost{0};

    template<class F> void onMain(F f) { QMetaObject::invokeMethod(owner, std::move(f), Qt::QueuedConnection); }
    bool make()
    {
        if (!control.initialize()) return false;
        auto *rhi = window->rhi();
        if (!rhi) return false;
        texture.reset(rhi->newTexture(QRhiTexture::RGBA8, size, 1, QRhiTexture::RenderTarget));
        depth.reset(rhi->newRenderBuffer(QRhiRenderBuffer::DepthStencil, size, 1));
        if (!texture->create() || !depth->create()) return false;
        target.reset(rhi->newTextureRenderTarget({QRhiColorAttachment(texture.get()), depth.get()}));
        pass.reset(target->newCompatibleRenderPassDescriptor());
        target->setRenderPassDescriptor(pass.get());
        out.reset(rhi->newTexture(QRhiTexture::RGBA8, {(size.width() + 3) / 4, size.height() * 3 / 2}, 1, QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource));
        if (!target->create() || !out->create()) return false;
        outTarget.reset(rhi->newTextureRenderTarget({QRhiColorAttachment(out.get())}));
        outPass.reset(outTarget->newCompatibleRenderPassDescriptor());
        outTarget->setRenderPassDescriptor(outPass.get());
        corners.reset(rhi->newBuffer(QRhiBuffer::Immutable, QRhiBuffer::VertexBuffer, 8 * sizeof(float)));
        numbers.reset(rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, 4 * sizeof(float)));
        sampler.reset(rhi->newSampler(QRhiSampler::Nearest, QRhiSampler::Nearest, QRhiSampler::None, QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge));
        if (!outTarget->create() || !corners->create() || !numbers->create() || !sampler->create()) return false;
        bindings.reset(rhi->newShaderResourceBindings());
        bindings->setBindings({QRhiShaderResourceBinding::uniformBuffer(0, QRhiShaderResourceBinding::FragmentStage, numbers.get()), QRhiShaderResourceBinding::sampledTexture(1, QRhiShaderResourceBinding::FragmentStage, texture.get(), sampler.get())});
        const QShader v = shader("film.vert.qsb"), f = shader("film.frag.qsb");
        if (!bindings->create() || !v.isValid() || !f.isValid()) return false;
        pipeline.reset(rhi->newGraphicsPipeline());
        pipeline->setTopology(QRhiGraphicsPipeline::TriangleStrip);
        pipeline->setShaderStages({{QRhiShaderStage::Vertex, v}, {QRhiShaderStage::Fragment, f}});
        QRhiVertexInputLayout l;
        l.setBindings({QRhiVertexInputBinding(2 * sizeof(float))});
        l.setAttributes({QRhiVertexInputAttribute(0, 0, QRhiVertexInputAttribute::Float2, 0)});
        pipeline->setVertexInputLayout(l);
        pipeline->setShaderResourceBindings(bindings.get());
        pipeline->setRenderPassDescriptor(outPass.get());
        return pipeline->create();
    }
    void run() override
    {
        bool works = make();
        if (works) onMain([this] { place(); }); else onMain([o = owner] { emit o->failed(); });
        {
            std::unique_lock l(lock);
            while (!isOver && begin < 0) {
                isWaiting = isPlaced;
                news.wait(l, [this] { return isOver || begin >= 0 || isPrepared || (isPlaced && !isWaiting); });
                isWaiting = false;
                // The first picture is taken over before the first frame is due.
                if (isPrepared) { control.beginFrame(); copy(l); control.endFrame(); }
            }
        }
        SoundTimer timer(false);
        while (works && !stops) {
            const double now = hostNow();
            const qint64 n = std::max<qint64>(last + 1, qint64(std::floor((now - begin) * rate + 0.25)));
            const double due = begin + double(n) / rate;
            if (due > now) { timer.waitUntil(std::chrono::steady_clock::now() + std::chrono::nanoseconds(qint64((due - now) * 1e9))); if (stops) break; }
            if (last >= 0 && n > last + 1) lost += int(n - last - 1);
            last = n;
            draw(due, n);
            if (taker.tick) taker.tick();
            // What the scene graph throws away on this thread waits for somebody to clear it.
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            if (window->rhi()->isDeviceLost()) { works = false; onMain([o = owner] { emit o->failed(); }); }
        }
        if (works) onMain([o = owner] { emit o->stopped(); });
        { std::unique_lock l(lock); news.wait(l, [this] { return isOver; }); }
        pipeline.reset(); bindings.reset(); sampler.reset(); corners.reset(); numbers.reset(); outTarget.reset(); outPass.reset(); out.reset(); target.reset(); pass.reset(); depth.reset(); texture.reset();
        control.invalidate();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    void draw(double t, qint64 n)
    {
        stage->setTime(t);
        control.beginFrame();
        if (needsSync) takeOver();
        if (!hasScene) { control.endFrame(); ++lost; return; }
        control.render();
        QRhiReadbackResult result;
        convert(control.commandBuffer(), &result);
        // Waits for the graphics chip. That costs nobody anything here.
        control.endFrame();
        if (result.data.isEmpty()) { ++lost; return; }
        QVideoFrame f(std::make_unique<FilmPicture>(std::move(result.data), form, out->pixelSize().width() * 4));
        f.setStartTime(n * 1000000 / rate); f.setEndTime((n + 1) * 1000000 / rate);
        taker.took(f, n);
    }
    void convert(QRhiCommandBuffer *cb, QRhiReadbackResult *result)
    {
        auto *rhi = window->rhi();
        auto *before = rhi->nextResourceUpdateBatch();
        if (!isFilled) {
            isFilled = true;
            static const float at[]{-1, -1, 1, -1, -1, 1, 1, 1};
            const float v[]{float(size.width()), float(size.height()), rhi->isYUpInFramebuffer() ? 1.f : 0.f, isSmall(size) ? 1.f : 0.f};
            before->uploadStaticBuffer(corners.get(), at);
            before->updateDynamicBuffer(numbers.get(), 0, sizeof v, v);
        }
        cb->beginPass(outTarget.get(), Qt::black, {1.0f, 0}, before);
        cb->setGraphicsPipeline(pipeline.get());
        cb->setViewport(QRhiViewport(0, 0, float(out->pixelSize().width()), float(out->pixelSize().height())));
        cb->setShaderResources();
        const QRhiCommandBuffer::VertexInput v(corners.get(), 0);
        cb->setVertexInput(0, 1, &v);
        cb->draw(4);
        auto *after = rhi->nextResourceUpdateBatch();
        after->readBackTexture(QRhiReadbackDescription(out.get()), result);
        cb->endPass(after);
    }
    /// Gets what changed from the main thread. When that is busy, the picture goes on without the change.
    void takeOver()
    {
        std::unique_lock l(lock);
        if (isOver || stops) return;
        isWaiting = true;
        if (!isAsked) { isAsked = true; onMain([this] { prepare(); }); }
        news.wait_for(l, std::chrono::milliseconds(hasScene ? std::min(10, 400 / rate) : 300), [this] { return isPrepared || isOver; });
        isWaiting = false;
        if (isPrepared) copy(l);
    }
    /// The main thread stands still meanwhile.
    void copy(std::unique_lock<std::mutex> &l)
    {
        needsSync = false;
        l.unlock();
        control.sync();
        l.lock();
        hasScene = true; isPrepared = false;
        news.notify_all();
    }
    /// On the main thread. It stands still only while the drawing thread copies what changed.
    void prepare()
    {
        control.polishItems();
        std::unique_lock l(lock);
        isAsked = false;
        if (isOver || !isWaiting) return;
        isPrepared = true;
        news.notify_all();
        news.wait(l, [this] { return !isPrepared || isOver; });
        isPrepared = false;
    }
    void place()
    {
        window->setRenderTarget(QQuickRenderTarget::fromRhiRenderTarget(target.get()));
        { std::lock_guard l(lock); isPlaced = true; news.notify_all(); }
        emit owner->ready();
    }
};

QVideoFrameFormat FilmCanvas::format(const QSize &pixels, int rate)
{
    QVideoFrameFormat f(pixels, QVideoFrameFormat::Format_NV12);
    f.setColorSpace(isSmall(pixels) ? QVideoFrameFormat::ColorSpace_BT601 : QVideoFrameFormat::ColorSpace_BT709); f.setColorTransfer(QVideoFrameFormat::ColorTransfer_BT709); f.setColorRange(QVideoFrameFormat::ColorRange_Video);
    f.setStreamFrameRate(rate);
    return f;
}
FilmCanvas::FilmCanvas(const QSize &pixels, int rate, Taker t) : d(std::make_unique<Private>())
{
    d->owner = this; d->size = pixels; d->rate = std::max(1, rate); d->taker = std::move(t);
    d->form = format(pixels, rate);
    d->window = std::make_unique<QQuickWindow>(&d->control);
    d->window->setColor(Qt::black);
    d->window->setGeometry(QRect({0, 0}, pixels));
    d->window->contentItem()->setSize(pixels);
    d->stage = Stagehand::of(d->window.get());
    connect(&d->control, &QQuickRenderControl::sceneChanged, this, [d = d.get()] { d->needsSync = true; }, Qt::DirectConnection);
    d->setObjectName(QStringLiteral("amvon.film"));
    d->control.prepareThread(d.get());
    d->start(QThread::HighPriority);
}
FilmCanvas::~FilmCanvas()
{
    { std::lock_guard l(d->lock); d->isOver = true; d->stops = true; d->news.notify_all(); }
    d->wait();
}
QQuickItem *FilmCanvas::root() const { return d->window->contentItem(); }
void FilmCanvas::start(double begin)
{
    // What is there already is handed over now, so that not even the first frame waits for it.
    d->prepare();
    std::lock_guard l(d->lock);
    d->begin = begin;
    d->news.notify_all();
}
void FilmCanvas::stop() { d->stops = true; }
int FilmCanvas::missed() const { return d->lost; }

} // namespace amvon
