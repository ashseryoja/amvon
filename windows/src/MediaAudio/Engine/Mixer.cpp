#include "Sound.h"
#include <QAudioSink>
#include <QMediaDevices>
#include <QThread>
#include <QTimer>
#include <cmath>

namespace amvon {

#ifndef Q_OS_WIN
SoundTimer::SoundTimer(bool isSound) { if (isSound) QThread::currentThread()->setPriority(QThread::TimeCriticalPriority); }
SoundTimer::~SoundTimer() = default;
void SoundTimer::waitUntil(std::chrono::steady_clock::time_point t) { std::this_thread::sleep_until(t); }
#endif

/// One sound card. The mixer lays its blocks in, the card takes them out when it needs them.
class SoundDevice : public QObject {
public:
    explicit SoundDevice(const QByteArray &id) : id(id) {}
    /// All below runs on the thread for devices, apart from `give` and `take`.
    void open()
    {
        const auto all = QMediaDevices::audioOutputs();
        QAudioDevice d = QMediaDevices::defaultAudioOutput();
        for (const auto &x : all) if (!id.isEmpty() && x.id() == id) d = x;
        if (d.isNull()) { close(); return; }
        if (sink && d.id() == now && sink->state() != QAudio::StoppedState) return;
        close();
        now = d.id();
        QAudioFormat f = d.preferredFormat();
        f.setSampleFormat(QAudioFormat::Float);
        QAudioFormat two = f;
        two.setChannelConfig(QAudioFormat::ChannelConfigStereo);
        if (d.isFormatSupported(two) || f.channelCount() < 1) f = two;
        channels = f.channelCount();
        {
            std::lock_guard l(m);
            resampler.prepare(f.sampleRate());
            isFilling = true; smooth = 0;
        }
        sink = std::make_unique<QAudioSink>(d, f);
        sink->setBufferFrameCount(f.sampleRate() / 50);
        connect(sink.get(), &QAudioSink::stateChanged, this, [this](QAudio::State s) {
            if (s != QAudio::StoppedState || !sink || sink->error() == QAudio::NoError) return;
            // Pulled out or taken over by another program: look again a little later, and not for ever.
            if (++tries < 8) QTimer::singleShot(300 * tries, this, [this] { close(); open(); });
        });
        sink->start([this](QSpan<float> s) { take(s.data(), int(s.size()) / channels); });
    }
    void close()
    {
        if (!sink) return;
        auto s = std::move(sink);
        s->disconnect(this);
        s->stop();
        now.clear();
    }
    void reopen() { tries = 0; open(); }

    void give(const float *s, int frames)
    {
        std::lock_guard l(m);
        // A card that takes nothing must not fill the memory.
        if (resampler.waiting() < sound::rate) resampler.feed(s, frames);
    }
private:
    static constexpr double wanted = 0.03 * sound::rate;
    void take(float *out, int frames)
    {
        std::lock_guard l(m);
        two.resize(size_t(frames) * 2);
        const double there = resampler.waiting();
        if (isFilling && there < wanted) std::fill(two.begin(), two.end(), 0.0f);
        else {
            isFilling = false;
            // Far behind after a pause of the card: jump, which nobody hears in the silence before.
            if (there > wanted + 0.15 * sound::rate) resampler.skip(there - wanted);
            smooth += (there - wanted - smooth) * std::min(1.0, double(frames) / sound::rate * 2);
            if (!resampler.make(two.data(), frames, std::clamp(smooth / sound::rate * 0.2, -0.004, 0.004))) isFilling = true;
        }
        if (channels == 2) std::copy(two.begin(), two.end(), out);
        else for (int i = 0; i < frames; ++i) {
            if (channels == 1) out[i] = (two[size_t(i) * 2] + two[size_t(i) * 2 + 1]) * 0.5f;
            else { std::fill_n(out + i * channels, channels, 0.0f); out[i * channels] = two[size_t(i) * 2]; out[i * channels + 1] = two[size_t(i) * 2 + 1]; }
        }
    }
    const QByteArray id;
    QByteArray now;
    std::unique_ptr<QAudioSink> sink;
    int channels = 2, tries = 0;
    std::mutex m;
    Resampler resampler;
    std::vector<float> two;
    bool isFilling = true;
    double smooth = 0;
};

Mixer::Mixer(bool silent) : silent(silent)
{
    if (!silent) {
        deviceThread = std::make_unique<QThread>();
        deviceThread->setObjectName(QStringLiteral("Amvon sound cards"));
        deviceThread->start();
    }
    thread = std::thread([this] { work(); });
}
Mixer::~Mixer()
{
    { std::lock_guard l(m); stops = true; }
    wake.notify_all();
    thread.join();
    if (deviceThread) {
        for (auto &b : buses) if (b.device) QMetaObject::invokeMethod(b.device.get(), [d = b.device.get()] { d->close(); }, Qt::BlockingQueuedConnection);
        buses.clear();
        deviceThread->quit(); deviceThread->wait();
    }
}
void Mixer::add(const std::shared_ptr<Voice> &v)
{
    { std::lock_guard l(m); voices.push_back(v); isAwake = true; }
    wake.notify_all();
}
std::shared_ptr<void> Mixer::listen(std::function<void(const float *, int)> receive)
{
    quint64 id;
    { std::lock_guard l(listeners->m); id = listeners->next++; listeners->all.insert(id, std::make_shared<std::function<void(const float *, int)>>(std::move(receive))); }
    { std::lock_guard l(m); isAwake = true; }
    wake.notify_all();
    // Gives itself back when nobody holds it, also after the mixer is gone.
    return std::shared_ptr<void>(new quint64(id), [w = std::weak_ptr(listeners)](void *p) {
        const auto id = std::unique_ptr<quint64>(static_cast<quint64 *>(p));
        if (const auto l = w.lock()) { std::lock_guard g(l->m); l->all.remove(*id); }
    });
}
void Mixer::devicesChanged()
{
    std::lock_guard l(m);
    for (auto &b : buses) if (b.device) QMetaObject::invokeMethod(b.device.get(), [d = b.device] { d->reopen(); }, Qt::QueuedConnection);
}
void Mixer::work()
{
    using namespace std::chrono;
    SoundTimer timer;
    constexpr auto step = nanoseconds(1'000'000'000LL * sound::block / sound::rate);
    auto next = steady_clock::now();
    double lastSound = 0;
    while (true) {
        {
            std::unique_lock l(m);
            if (stops) return;
            const bool isWanted = !voices.empty() || [&] { std::lock_guard g(listeners->m); return !listeners->all.isEmpty(); }();
            if (isWanted) lastSound = hostNow();
            // Nothing sounds and nobody listens: the thread sleeps until something does. Cards are let go, or the computer would never rest.
            else if (hostNow() - lastSound > 5) {
                for (auto &b : buses) if (b.device) QMetaObject::invokeMethod(b.device.get(), [d = b.device] { d->close(); }, Qt::QueuedConnection);
                buses.clear();
                isAwake = false;
                wake.wait(l, [this] { return stops || isAwake; });
                if (stops) return;
                next = steady_clock::now();
                lastSound = hostNow();
            }
        }
        // The computer slept, or was far too busy: go on from now.
        if (steady_clock::now() - next > milliseconds(300)) next = steady_clock::now();
        timer.waitUntil(next);
        mix(duration<double>(next.time_since_epoch()).count());
        next += step;
    }
}
void Mixer::mix(double now)
{
    std::vector<std::shared_ptr<Voice>> all;
    { std::lock_guard l(m); all = voices; }
    constexpr int n = sound::block;
    total.assign(size_t(n) * 2, 0);
    for (auto &b : buses) b.samples.assign(size_t(n) * 2, 0);
    std::vector<Voice *> gone;
    for (const auto &v : all) {
        one.assign(size_t(n) * 2, 0);
        if (!v->render(one.data(), n, now)) gone.push_back(v.get());
        for (size_t i = 0; i < one.size(); ++i) total[i] += one[i];
        if (silent) continue;
        const QByteArray id = v->device();
        auto b = std::find_if(buses.begin(), buses.end(), [&](const Bus &x) { return x.id == id; });
        if (b == buses.end()) {
            std::lock_guard l(m);
            buses.push_back({id, std::shared_ptr<SoundDevice>(new SoundDevice(id), [](SoundDevice *d) { d->deleteLater(); }), std::vector<float>(size_t(n) * 2, 0), now});
            b = buses.end() - 1;
            b->device->moveToThread(deviceThread.get());
            QMetaObject::invokeMethod(b->device.get(), [d = b->device] { d->open(); }, Qt::QueuedConnection);
        }
        b->lastUse = now;
        for (size_t i = 0; i < one.size(); ++i) b->samples[i] += one[i];
    }
    for (auto &b : buses) if (b.device) { for (auto &x : b.samples) x = std::clamp(x, -1.0f, 1.0f); b.device->give(b.samples.data(), n); }
    // A card nothing plays on any more is let go.
    if (std::any_of(buses.begin(), buses.end(), [&](const Bus &b) { return now - b.lastUse > 5; })) {
        std::lock_guard l(m);
        std::erase_if(buses, [&](Bus &b) {
            if (now - b.lastUse <= 5) return false;
            if (b.device) QMetaObject::invokeMethod(b.device.get(), [d = b.device] { d->close(); }, Qt::QueuedConnection);
            return true;
        });
    }
    float l = 0, r = 0;
    for (int i = 0; i < n; ++i) {
        auto &a = total[size_t(i) * 2], &b = total[size_t(i) * 2 + 1];
        a = std::clamp(a, -1.0f, 1.0f); b = std::clamp(b, -1.0f, 1.0f);
        l = std::max(l, std::abs(a)); r = std::max(r, std::abs(b));
    }
    // Falls by 20 dB in half a second, as meters do.
    left = std::max(l, left.load() * 0.955f); right = std::max(r, right.load() * 0.955f);
    QList<std::shared_ptr<std::function<void(const float *, int)>>> ears;
    { std::lock_guard g(listeners->m); ears = listeners->all.values(); }
    for (const auto &e : ears) (*e)(total.data(), n);
    if (!gone.empty()) {
        std::lock_guard g(m);
        std::erase_if(voices, [&](const auto &v) { return std::find(gone.begin(), gone.end(), v.get()) != gone.end(); });
    }
}

} // namespace amvon
