#pragma once
#include "Core/DayTime.h"
#include "Screens/NDI/NDILibrary.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QThread>
#include <atomic>
#include <cmath>
#include <memory>
#include <optional>
#include <thread>
#include <vector>

// Receives NDI the way another computer would, on this computer only: the tests must not show up in anybody's network.

namespace amvon::tests {

/// Runs something slow on another thread while this one goes on, as the program does.
template<class F> auto meanwhile(F f)
{
    std::optional<decltype(f())> r;
    std::atomic<bool> isDone{false};
    std::thread t([&] { r = f(); isDone = true; });
    while (!isDone) { QCoreApplication::processEvents(QEventLoop::AllEvents, 5); QThread::usleep(300); }
    t.join();
    return std::move(*r);
}
class Receiver {
public:
    struct Picture {
        int width = 0, height = 0;
        int32_t format = 0;
        double rate = 0, at = 0;
        std::vector<uint8_t> bytes;
        /// Red, green, blue and alpha, 0…1. Places count 0…1 too.
        std::vector<double> colour(double x, double y) const
        {
            const size_t i = size_t(std::min(height - 1, int(y * height)) * width + std::min(width - 1, int(x * width))) * 4;
            return {bytes[i + 2] / 255.0, bytes[i + 1] / 255.0, bytes[i] / 255.0, bytes[i + 3] / 255.0};
        }
    };
    struct Heard { int rate = 0, channels = 0; std::vector<float> samples; };
    /// To be asked before the library is opened for the first time.
    static bool isPossible()
    {
        static const bool r = [] {
            const QString f = QDir::temp().filePath(QStringLiteral("amvon-ndi-tests"));
            QDir().mkpath(f);
            QFile c(f + QStringLiteral("/ndi-config.v1.json"));
            if (!c.open(QIODevice::WriteOnly)) return false;
            c.write(R"({"ndi":{"adapters":{"allowed":["127.0.0.1"]},"networks":{"ips":"127.0.0.1","discovery":""}}})");
            c.close();
            qputenv("NDI_CONFIG_DIR", QDir::toNativeSeparators(f).toUtf8());
            return NDILibrary::isInstalled() && NDILibrary::shared();
        }();
        return r;
    }
    /// Names of the signals somebody looking for them finds.
    static QStringList find(const QString &wanted, double seconds = 6, const QByteArray &group = {})
    {
        return meanwhile([=] {
            const auto *ndi = NDILibrary::shared();
            const auto list = ndi->function<ndi::FindSources>("find_get_current_sources");
            const ndi::FinderSettings s{true, group.isEmpty() ? nullptr : group.constData(), nullptr};
            void *f = ndi->function<ndi::FindCreate>("find_create_v2")(&s);
            QStringList names;
            for (const double limit = steadySeconds() + seconds; f && steadySeconds() < limit; QThread::msleep(20)) {
                uint32_t n = 0;
                const auto *l = list(f, &n);
                names.clear();
                for (uint32_t i = 0; i < n; ++i) if (l[i].name) names.append(QString::fromUtf8(l[i].name));
                if (!names.filter(wanted).isEmpty()) break;
            }
            if (f) ndi->function<ndi::FindDestroy>("find_destroy")(f);
            return names;
        });
    }
    static std::unique_ptr<Receiver> to(const QString &name, const QByteArray &group = {})
    {
        const auto l = find(QStringLiteral("(%1)").arg(name), 6, group).filter(QStringLiteral("(%1)").arg(name));
        if (l.isEmpty()) return nullptr;
        const QByteArray n = l[0].toUtf8();
        const ndi::ReceiverSettings s{{n.constData(), nullptr}, 0, 100, false, nullptr}; // always blue, green, red, alpha
        void *me = NDILibrary::shared()->function<ndi::ReceiveCreate>("recv_create_v3")(&s);
        return me ? std::unique_ptr<Receiver>(new Receiver(me)) : nullptr;
    }
    ~Receiver() { NDILibrary::shared()->function<ndi::ReceiveDestroy>("recv_destroy")(me); }
    std::optional<Picture> picture(int ms = 3000, bool copies = true) { return meanwhile([=, this] { return take(ms, copies); }); }
    /// The newest of the next `n`.
    std::optional<Picture> last(int n = 6) { return meanwhile([=, this] { std::optional<Picture> p; for (int i = 0; i < n; ++i) p = take(3000, i == n - 1); return p; }); }
    /// When pictures arrive within `seconds`.
    std::vector<double> moments(double seconds) { return meanwhile([=, this] { std::vector<double> l; for (const double end = steadySeconds() + seconds; steadySeconds() < end;) if (const auto p = take(100, false)) l.push_back(p->at); return l; }); }
    /// Sound of one channel that arrives within `seconds`.
    Heard sound(double seconds)
    {
        return meanwhile([=, this] {
            Heard h;
            for (const double end = steadySeconds() + seconds; steadySeconds() < end;) {
                ndi::AudioFrame a{};
                if (capture(me, nullptr, &a, nullptr, 50) != 2 || !a.data) continue;
                h.rate = a.sampleRate; h.channels = a.channels;
                const auto *f = reinterpret_cast<const float *>(a.data);
                h.samples.insert(h.samples.end(), f, f + a.samples);
                freeAudio(me, &a);
            }
            return h;
        });
    }
    std::optional<Picture> take(int ms, bool copies)
    {
        for (const double end = steadySeconds() + ms / 1000.0; steadySeconds() < end;) {
            ndi::VideoFrame v{};
            if (capture(me, &v, nullptr, nullptr, 100) != 1 || !v.data) continue;
            Picture p{v.width, v.height, v.format, double(v.rateN) / v.rateD, steadySeconds(), {}};
            if (copies) for (int y = 0; y < v.height; ++y) p.bytes.insert(p.bytes.end(), v.data + size_t(y) * v.stride, v.data + size_t(y) * v.stride + v.width * 4);
            freeVideo(me, &v);
            return p;
        }
        return std::nullopt;
    }
    /// As a mixer does.
    void light(bool program, bool preview) { const ndi::Tally t{program, preview}; NDILibrary::shared()->function<ndi::ReceiveTally>("recv_set_tally")(me, &t); }
private:
    explicit Receiver(void *m) : me(m)
    {
        const auto *n = NDILibrary::shared();
        capture = n->function<ndi::ReceiveCapture>("recv_capture_v3"); freeVideo = n->function<ndi::ReceiveFreeVideo>("recv_free_video_v2"); freeAudio = n->function<ndi::ReceiveFreeAudio>("recv_free_audio_v3");
    }
    void *me;
    ndi::ReceiveCapture capture;
    ndi::ReceiveFreeVideo freeVideo;
    ndi::ReceiveFreeAudio freeAudio;
};

} // namespace amvon::tests
