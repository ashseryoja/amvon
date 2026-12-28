#include "Handover.h"
#include "Core/DayTime.h"
#include "Render/OutputNodes.h"
#include <QCoreApplication>
#include <QEvent>
#include <QQuickWindow>
#include <QThread>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace amvon {

struct Handover::Shared {
    std::mutex lock;
    std::condition_variable news;
    bool isDrawing = false; ///< at a frame, or about to begin the next one at once
    bool isPending = false; ///< the main thread has something to hand over
    bool isAsked = false;   ///< it was told to come
    bool isWaiting = false; ///< the drawing thread waits for it
    bool hasCome = false;
};

Handover::Handover(QQuickWindow *w) : QObject(w), window(w), s(std::make_shared<Shared>())
{
    late.setSingleShot(true);
    late.setInterval(50);
    connect(&late, &QTimer::timeout, this, [this] { pass(); });
    auto *main = thread();
    // On the drawing thread, before and after every frame.
    connect(w, &QQuickWindow::beforeRendering, w, [s = s, main] {
        if (QThread::currentThread() == main) return;
        const std::lock_guard l(s->lock);
        s->isDrawing = true;
    }, Qt::DirectConnection);
    connect(w, &QQuickWindow::frameSwapped, w, [this, s = s, main, clock = Stagehand::of(w)->shared()] {
        if (QThread::currentThread() == main) return;
        std::unique_lock l(s->lock);
        if (s->isPending) {
            s->hasCome = false;
            s->isWaiting = true;
            if (!s->isAsked) { s->isAsked = true; QMetaObject::invokeMethod(this, [this] { come(); }, Qt::QueuedConnection); }
            // When the main thread is busy the picture goes on without the change.
            const bool hasCome = s->news.wait_for(l, std::chrono::milliseconds(4), [&] { return s->hasCome; });
            s->isWaiting = false;
            if (hasCome) {
                // It is a few steps away from standing in the queue. Beginning a frame now would leave it there until that is over.
                l.unlock();
                for (const double until = steadySeconds() + 0.0001; steadySeconds() < until;) std::this_thread::yield();
                l.lock();
            }
        }
        s->isDrawing = clock->isMoving;
    }, Qt::DirectConnection);
    // On the main thread, when all is laid out and ready to be taken.
    connect(w, &QQuickWindow::afterAnimating, w, [s = s] {
        const std::lock_guard l(s->lock);
        s->hasCome = true;
        s->news.notify_all();
    }, Qt::DirectConnection);
    w->installEventFilter(this);
}
bool Handover::eventFilter(QObject *o, QEvent *e)
{
    if (o != window || e->type() != QEvent::UpdateRequest || isPassing) return false;
    {
        const std::lock_guard l(s->lock);
        s->isPending = s->isDrawing;
        if (s->isPending) { if (!late.isActive()) late.start(); return true; }
    }
    late.stop();
    return false;
}
void Handover::come()
{
    {
        const std::lock_guard l(s->lock);
        s->isAsked = false;
        // Too late: it is at the next frame already and asks again after it.
        if (!s->isPending || (s->isDrawing && !s->isWaiting)) return;
    }
    pass();
}
void Handover::pass()
{
    { const std::lock_guard l(s->lock); s->isPending = false; }
    late.stop();
    isPassing = true;
    QEvent e(QEvent::UpdateRequest);
    QCoreApplication::sendEvent(window, &e);
    isPassing = false;
}

} // namespace amvon
