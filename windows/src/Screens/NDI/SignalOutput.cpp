#include "SignalOutput.h"
#include "Render/OutputView.h"
#include <QTimer>
#include <algorithm>
#include <cmath>

namespace amvon {

struct SignalOutput::Board {
    std::mutex lock;
    SignalCanvas *canvas = nullptr;
    std::shared_ptr<SignalSender> sender;
    QObject *ear = nullptr;
};
SignalOutput::SignalOutput(const OutputPlan::Item &i, SoundSource *s, std::function<void(const SignalState &)> st) : now(i), sound(s), state(std::move(st)), board(std::make_shared<Board>()), ear(std::make_unique<QObject>())
{
    board->ear = ear.get();
    rebuild();
    connectSender();
}
SignalOutput::~SignalOutput()
{
    { std::lock_guard l(board->lock); board->canvas = nullptr; board->sender.reset(); board->ear = nullptr; }
    mine.reset();
    delete surface;
    canvas.reset();
}
QSize SignalOutput::size(const OutputPlan::Item &i)
{
    const auto whole = [](double v) { return int(std::clamp(std::round(v / 2) * 2, 16.0, 8192.0)); };
    return {whole(i.size.width * i.region.width()), whole(i.size.height * i.region.height())};
}
void SignalOutput::rebuild()
{
    const QSize s = size(now);
    if (canvas && s == pixels && alpha == signal().alpha) return;
    { std::lock_guard l(board->lock); board->canvas = nullptr; }
    delete surface; surface = nullptr;
    canvas.reset();
    isBroken = false;
    pixels = s; alpha = signal().alpha;
    canvas = std::make_unique<SignalCanvas>(s, alpha, [b = board](std::shared_ptr<SignalFrame> f) {
        std::shared_ptr<SignalSender> to;
        { std::lock_guard l(b->lock); to = b->sender; }
        if (to) to->offer(std::move(f));
    });
    auto *c = canvas.get();
    QObject::connect(c, &SignalCanvas::ready, ear.get(), [this] { take(); });
    QObject::connect(c, &SignalCanvas::failed, ear.get(), [this](bool wasReady) {
        if (!wasReady) { isBroken = true; mine.reset(); { std::lock_guard l(board->lock); board->sender.reset(); } ++number; if (state) state({SignalState::State::Failed, name(), 0}); return; }
        // The driver needs a moment to come back.
        QTimer::singleShot(500, ear.get(), [this] { pixels = {}; rebuild(); });
    });
    std::lock_guard l(board->lock);
    board->canvas = c;
}
void SignalOutput::take()
{
    surface = new OutputSurface(now, canvas->root());
    surface->setSize(pixels);
    surface->setPattern(pattern, true);
    // What is on air already should be there from the first frame instead of fading in.
    surface->refresh();
}
void SignalOutput::connectSender()
{
    if (isBroken) return;
    const auto s = signal();
    if (!mine || mine->name() != name() || mine->groups() != s.groups) {
        const int n = ++number;
        mine.reset();
        { std::lock_guard l(board->lock); board->sender.reset(); }
        mine = std::make_shared<SignalSender>(name(), s.groups, sound,
            [b = board](double t, bool isFirst) { std::lock_guard l(b->lock); if (b->canvas) b->canvas->want(t, isFirst); },
            [b = board, this, n](const SignalState &st) {
                std::lock_guard l(b->lock);
                if (b->ear) QMetaObject::invokeMethod(b->ear, [this, n, st] { if (n == number && state) state(st); }, Qt::QueuedConnection);
            });
        std::lock_guard l(board->lock);
        board->sender = mine;
    }
    mine->pace(s.rateN, s.rateD, now.target.delayFrames, s.sendsSound);
}
void SignalOutput::update(const OutputPlan::Item &i)
{
    if (i == now) return;
    const auto old = now;
    now = i;
    rebuild();
    if (surface) surface->setItem(i);
    connectSender();
    if (mine && (old.target != i.target || old.size != i.size)) mine->refresh();
}
void SignalOutput::show(std::optional<TestPattern> p) { pattern = p; if (surface) surface->setPattern(p); }

} // namespace amvon
