#include "SignalSender.h"
#include "Core/DayTime.h"
#include "Core/Feature.h"
#include "NDILibrary.h"
#include "Pace.h"
#include <QSet>
#include <algorithm>
#include <condition_variable>
#include <deque>
#include <thread>

namespace amvon {

// MARK: Sound
void SignalVoice::empty() { std::lock_guard l(lock); held.clear(); }
void SignalVoice::add(const float *s, int frames)
{
    std::lock_guard l(lock);
    held.insert(held.end(), s, s + size_t(frames) * 2);
    // Four seconds are more than the longest delay.
    if (constexpr size_t most = 96000 * 4; held.size() > most) held.erase(held.begin(), held.begin() + std::ptrdiff_t(held.size() - most));
}
std::vector<float> SignalVoice::take(double seconds)
{
    std::lock_guard l(lock);
    const auto wait = size_t(seconds * 48000) * 2;
    if (held.size() < wait + 2) return {};
    const size_t n = (held.size() - wait) / 2;
    std::vector<float> r(n * 2);
    for (size_t i = 0; i < n; ++i) { r[i] = held[i * 2]; r[n + i] = held[i * 2 + 1]; }
    held.erase(held.begin(), held.begin() + std::ptrdiff_t(n * 2));
    return r;
}

// MARK: Names
namespace {
/// One name can be sent only once: an output that was just switched off or changed first has to be gone.
struct Names {
    std::mutex lock;
    std::condition_variable left;
    QSet<QString> taken;
    int running = 0;
    static Names &all() { static Names n; return n; }
};
}

// MARK: Sender
struct SignalSender::Shared {
    QString name, groups;
    SoundSource *sound = nullptr;
    std::function<void(double, bool)> wants;
    std::function<void(const SignalState &)> changed;
    SignalVoice voice;
    mutable std::mutex lock;
    bool isStopped = false, sendsSound = false, isStale = true;
    int rateN = 60, rateD = 1, delay = 0;
    std::shared_ptr<SignalFrame> newest;
    Counts counts;
    SignalState state;

    void tell(SignalState::State st, int receivers = 0, const ndi::Tally &lights = {})
    {
        SignalState n = state;
        n.state = st; n.receivers = receivers; n.isOnProgram = lights.onProgram; n.isOnPreview = lights.onPreview;
        if (n == state) return;
        state = n;
        changed(n);
    }
    bool isOver() const { std::lock_guard l(lock); return isStopped; }
    void run();
    void send(const NDILibrary &ndi, void *me);
};
SignalSender::SignalSender(const QString &name, const QString &groups, SoundSource *sound, std::function<void(double, bool)> wants, std::function<void(const SignalState &)> changed) : s(std::make_shared<Shared>())
{
    s->name = name; s->groups = groups; s->sound = sound; s->wants = std::move(wants); s->changed = std::move(changed);
    auto &names = Names::all();
    { std::lock_guard l(names.lock); ++names.running; }
    std::thread([s = s] {
        s->run();
        auto &names = Names::all();
        std::lock_guard l(names.lock);
        --names.running;
        names.left.notify_all();
    }).detach();
}
SignalSender::~SignalSender() { std::lock_guard l(s->lock); s->isStopped = true; }
QString SignalSender::name() const { return s->name; }
QString SignalSender::groups() const { return s->groups; }
void SignalSender::pace(int n, int d, int delay, bool sound) { std::lock_guard l(s->lock); s->rateN = qMax(1, n); s->rateD = qMax(1, d); s->delay = qBound(0, delay, 60); s->sendsSound = sound; }
void SignalSender::offer(std::shared_ptr<SignalFrame> f) { std::lock_guard l(s->lock); s->newest = std::move(f); }
void SignalSender::refresh() { std::lock_guard l(s->lock); s->isStale = true; }
SignalSender::Counts SignalSender::counts() const { std::lock_guard l(s->lock); return s->counts; }
bool SignalSender::waitForAll(int ms)
{
    auto &names = Names::all();
    std::unique_lock l(names.lock);
    return names.left.wait_for(l, std::chrono::milliseconds(ms), [&] { return names.running == 0; });
}

void SignalSender::Shared::run()
{
    auto &names = Names::all();
    {
        std::unique_lock l(names.lock);
        names.left.wait_for(l, std::chrono::seconds(1), [&] { return !names.taken.contains(name); });
        if (isOver() || names.taken.contains(name)) return;
        names.taken.insert(name);
    }
    const auto *ndi = NDILibrary::shared();
    const QByteArray n = name.toUtf8(), g = groups.toUtf8();
    const ndi::SenderSettings settings{n.constData(), g.isEmpty() ? nullptr : g.constData(), false, false};
    void *me = ndi ? ndi->create(&settings) : nullptr;
    if (me) { send(*ndi, me); ndi->destroy(me); }
    else tell(SignalState::State::Failed);
    std::lock_guard l(names.lock);
    names.taken.remove(name);
    names.left.notify_all();
}
void SignalSender::Shared::send(const NDILibrary &ndi, void *me)
{
    if (const auto *f = ndi.source(me); f && f->name) state.name = QString::fromUtf8(f->name);
    std::deque<std::shared_ptr<SignalFrame>> line;
    std::shared_ptr<SignalFrame> leaving; // the library reads it until it gets the next one
    std::shared_ptr<void> ear;
    double begin = 0, n = 0, checked = -1;
    int paceN = 0, paceD = 0, receivers = 0;
    Pace clock;
    tell(SignalState::State::Sending);
    while (true) {
        int rN, rD, k;
        bool speaks;
        { std::lock_guard l(lock); if (isStopped) break; rN = rateN; rD = rateD; k = delay; speaks = sendsSound && sound; }
        double now = steadySeconds();
        if (receivers == 0 || now - checked > 0.25) {
            // With nobody there this waits until somebody comes.
            const int before = receivers;
            receivers = ndi.connections(me, before == 0 ? 200 : 0);
            now = checked = steadySeconds();
            ndi::Tally lights{};
            if (receivers > 0 && ndi.tally) ndi.tally(me, &lights, 0);
            tell(SignalState::State::Sending, receivers, lights);
            if (receivers == 0) {
                if (before != 0) { ndi.video(me, nullptr); leaving.reset(); line.clear(); ear.reset(); }
                std::lock_guard l(lock);
                newest.reset(); isStale = true;
                continue;
            }
            if (before == 0) paceN = paceD = 0;
        }
        const double step = double(rD) / rN;
        if (speaks != (ear != nullptr)) {
            ear.reset();
            voice.empty();
            if (speaks) ear = sound->listen([this](const float *s, int frames) { voice.add(s, frames); });
        }
        if (paceN != rN || paceD != rD || now - (begin + n * step) > 0.25) { paceN = rN; paceD = rD; begin = now; n = 0; }
        const double due = begin + n * step;
        bool isFirst;
        { std::lock_guard l(lock); isFirst = std::exchange(isStale, false); }
        wants(due + step, isFirst);
        clock.until(due);
        if (ear) {
            auto s = voice.take(k * step);
            if (!s.empty()) {
                ndi::AudioFrame a{};
                a.sampleRate = 48000; a.channels = 2; a.samples = int32_t(s.size() / 2); a.timecode = ndi::automaticTimecode; a.format = ndi::formatFloat;
                a.data = reinterpret_cast<uint8_t *>(s.data()); a.stride = int32_t(s.size() / 2 * sizeof(float));
                ndi.audio(me, &a);
            }
        }
        { std::lock_guard l(lock); if (newest) line.push_back(newest); }
        while (line.size() > size_t(k) + 1) line.pop_front();
        if (!line.empty()) {
            const auto f = line.front();
            ndi::VideoFrame v{};
            v.width = f->size.width(); v.height = f->size.height(); v.format = f->hasAlpha ? ndi::formatUYVA : ndi::formatUYVY; v.rateN = rN; v.rateD = rD; v.aspect = float(v.width) / float(v.height);
            v.scan = 1; v.timecode = ndi::automaticTimecode; v.data = const_cast<uint8_t *>(f->data()); v.stride = f->stride();
            const bool isLate = steadySeconds() - due > step / 2;
            // Returns at once.
            ndi.video(me, &v);
            leaving = f;
            std::lock_guard l(lock);
            ++counts.sent;
            if (isLate) ++counts.late;
        }
        n += 1;
    }
    ear.reset();
    ndi.video(me, nullptr);
}

} // namespace amvon
