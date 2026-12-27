#include "SignalCanvas.h"
#include "Render/OutputNodes.h"
#include <QCoreApplication>
#include <QPointer>
#include <QQuickRenderControl>
#include <QQuickRenderTarget>
#include <QQuickWindow>
#include <QThread>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>

namespace amvon {

struct SignalCanvas::Private : QThread {
    SignalCanvas *owner;
    QSize size;
    NDISignal::Alpha alpha;
    std::function<void(std::shared_ptr<SignalFrame>)> done;
    QQuickRenderControl control;
    std::unique_ptr<QQuickWindow> window;
    Stagehand *stage = nullptr;
    bool isReady = false; ///< main thread

    // The drawing thread's own.
    std::unique_ptr<QRhiTexture> texture;
    std::unique_ptr<QRhiRenderBuffer> depth;
    std::unique_ptr<QRhiTextureRenderTarget> target;
    std::unique_ptr<QRhiRenderPassDescriptor> pass;
    std::unique_ptr<SignalConverter> converter;
    bool hasScene = false;

    // Between the threads.
    std::mutex lock;
    std::condition_variable news;
    bool isOver = false, isPlaced = false, hasWish = false, isAnyway = false, isWaiting = false, isAsked = false, isMissed = false, isPrepared = false;
    double time = 0;
    std::atomic<bool> needsSync{true}, needsFrame{true};
    std::atomic<int> count{0};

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
        if (!target->create()) return false;
        converter = SignalConverter::make(rhi, texture.get(), alpha);
        return converter != nullptr;
    }
    void run() override
    {
        bool works = make();
        if (works) onMain([this] { place(); }); else onMain([o = owner] { emit o->failed(false); });
        while (works) {
            double t;
            bool anyway;
            {
                std::unique_lock l(lock);
                // The main thread came while a picture was being drawn: it is asked again at once.
                if (std::exchange(isMissed, false) && needsSync) ask();
                isWaiting = true;
                news.wait(l, [this] { return isOver || isPrepared || (hasWish && isPlaced); });
                isWaiting = false;
                if (isOver) break;
                if (isPrepared) {
                    // It took longer than the last picture could wait. The next one shows what changed.
                    control.beginFrame();
                    copy(l);
                    control.endFrame();
                    needsFrame = true;
                    continue;
                }
                hasWish = false; t = time; anyway = std::exchange(isAnyway, false);
            }
            if (!anyway && !needsSync && !needsFrame) continue;
            draw(t, anyway);
            // What the scene graph throws away on this thread waits for somebody to clear it.
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            if (window->rhi()->isDeviceLost()) { works = false; onMain([o = owner] { emit o->failed(true); }); }
        }
        { std::unique_lock l(lock); news.wait(l, [this] { return isOver; }); }
        converter.reset(); target.reset(); pass.reset(); depth.reset(); texture.reset();
        control.invalidate();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    void draw(double t, bool anyway)
    {
        stage->setTime(t);
        control.beginFrame();
        const bool isSynced = needsSync && takeOver();
        if (!hasScene || (!isSynced && !needsFrame && !anyway)) {
            control.endFrame();
            // Nothing was handed over yet: an empty picture is not what was asked for.
            if (anyway) { std::lock_guard l(lock); isAnyway = true; }
            return;
        }
        needsFrame = false; // what moves asks again while it is drawn
        control.render();
        const auto f = converter->convert(control.commandBuffer());
        // Waits for the graphics processor. That costs nobody anything here, and the picture has a whole frame of time.
        control.endFrame();
        if (f && f->isWhole()) { ++count; done(f); }
    }
    void ask() { if (!isAsked) { isAsked = true; onMain([this] { prepare(); }); } }
    /// Gets what changed from the main thread. When that is busy, the picture goes on without the change.
    bool takeOver()
    {
        std::unique_lock l(lock);
        if (isOver) return false;
        isWaiting = true;
        ask();
        news.wait_for(l, std::chrono::milliseconds(4), [this] { return isPrepared || isOver; });
        isWaiting = false;
        if (!isPrepared) return false;
        copy(l);
        return true;
    }
    /// The main thread stands still meanwhile.
    void copy(std::unique_lock<std::mutex> &l)
    {
        needsSync = false;
        l.unlock();
        control.sync();
        l.lock();
        hasScene = true;
        isPrepared = false;
        news.notify_all();
    }
    /// On the main thread. It stands still only while the drawing thread copies what changed.
    void prepare()
    {
        control.polishItems();
        std::unique_lock l(lock);
        isAsked = false;
        if (isOver) return;
        if (!isWaiting) { isMissed = true; return; }
        isPrepared = true;
        news.notify_all();
        news.wait(l, [this] { return !isPrepared; });
    }
    void place()
    {
        window->setRenderTarget(QQuickRenderTarget::fromRhiRenderTarget(target.get()));
        isReady = true;
        emit owner->ready();
        std::lock_guard l(lock);
        isPlaced = true; isAnyway = true;
        news.notify_all();
    }
};

SignalCanvas::SignalCanvas(const QSize &pixels, NDISignal::Alpha alpha, std::function<void(std::shared_ptr<SignalFrame>)> done) : d(std::make_unique<Private>())
{
    d->owner = this; d->size = pixels; d->alpha = alpha; d->done = std::move(done);
    d->window = std::make_unique<QQuickWindow>(&d->control);
    d->window->setColor(Qt::transparent);
    d->window->setGeometry(QRect({0, 0}, pixels));
    d->window->contentItem()->setSize(pixels);
    d->stage = Stagehand::of(d->window.get());
    // The first may come from the drawing thread, while something moves.
    connect(&d->control, &QQuickRenderControl::renderRequested, this, [d = d.get()] { d->needsFrame = true; }, Qt::DirectConnection);
    connect(&d->control, &QQuickRenderControl::sceneChanged, this, [d = d.get()] { d->needsSync = true; }, Qt::DirectConnection);
    d->setObjectName(QStringLiteral("amvon.signal"));
    d->control.prepareThread(d.get());
    d->start(QThread::HighPriority);
}
SignalCanvas::~SignalCanvas()
{
    { std::lock_guard l(d->lock); d->isOver = true; d->news.notify_all(); }
    d->wait();
}
QQuickItem *SignalCanvas::root() const { return d->window->contentItem(); }
bool SignalCanvas::isReady() const { return d->isReady; }
void SignalCanvas::want(double t, bool anyway) { std::lock_guard l(d->lock); d->hasWish = true; d->time = t; d->isAnyway = d->isAnyway || anyway; d->news.notify_all(); }
int SignalCanvas::drawn() const { return d->count; }

} // namespace amvon
