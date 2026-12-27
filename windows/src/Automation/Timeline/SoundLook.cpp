#include "SoundLook.h"
#include <QAudioBuffer>
#include <QAudioDecoder>
#include <QFileInfo>
#include <QThread>
#include <QUrl>
#include <algorithm>
#include <atomic>
#include <cmath>

namespace amvon {

QList<float> SoundLook::fold(const QList<float> &fine, qsizetype count)
{
    if (fine.isEmpty()) return {};
    count = std::min(count, fine.size());
    QList<float> out(count, 0.f);
    float top = 0.0001f;
    for (qsizetype i = 0; i < fine.size(); ++i) { auto &o = out[i * count / fine.size()]; o = std::max(o, fine[i]); top = std::max(top, fine[i]); }
    for (auto &x : out) x /= top;
    return out;
}

namespace {
class Reading : public QObject {
public:
    Reading(const QString &path, std::shared_ptr<std::atomic<bool>> stop, std::function<void(const std::optional<SoundLook> &)> done) : path(path), stop(std::move(stop)), done(std::move(done)) {}
    void start()
    {
        if (!QFileInfo(path).isFile()) { end(false); return; }
        decoder = new QAudioDecoder(this);
        connect(decoder, &QAudioDecoder::bufferReady, this, [this] {
            if (isOver) return;
            if (*stop) { isOver = true; thread()->quit(); return; }
            const auto b = decoder->read();
            const auto f = b.format();
            if (!b.isValid() || f.sampleRate() <= 0) return;
            const char *p = b.constData<char>();
            // Every fourth sample shows the same picture for a quarter of the work.
            for (qsizetype i = 0; i < b.frameCount(); ++i) {
                if ((frames + i) % 4 == 0) loudest = std::max(loudest, std::abs(f.normalizedSampleValue(p + i * f.bytesPerFrame())));
                if ((frames + i) % 256 == 255) { fine.append(loudest); loudest = 0; }
            }
            frames += b.frameCount();
            rate = f.sampleRate();
        });
        connect(decoder, &QAudioDecoder::finished, this, [this] { end(frames > 0); });
        connect(decoder, qOverload<QAudioDecoder::Error>(&QAudioDecoder::error), this, [this] { end(double(frames) > rate / 2); }); // damaged near its end: what could be read counts
        decoder->setSource(QUrl::fromLocalFile(path));
        decoder->start();
    }
private:
    void end(bool ok)
    {
        if (isOver) return;
        isOver = true;
        if (ok) done(SoundLook{double(frames) / rate, SoundLook::fold(fine, 4000)}); else done(std::nullopt);
        thread()->quit();
    }
    QString path;
    std::shared_ptr<std::atomic<bool>> stop;
    std::function<void(const std::optional<SoundLook> &)> done;
    QAudioDecoder *decoder = nullptr;
    QList<float> fine;
    float loudest = 0;
    qint64 frames = 0;
    double rate = 48000;
    bool isOver = false;
};
}

std::shared_ptr<void> SoundLook::read(const QString &path, QObject *home, std::function<void(const std::optional<SoundLook> &)> done)
{
    // The thread belongs to whoever holds the result, and is over before that is gone.
    struct Hold {
        std::shared_ptr<std::atomic<bool>> stop = std::make_shared<std::atomic<bool>>(false);
        std::shared_ptr<int> alive = std::make_shared<int>(0);
        QThread thread;
        ~Hold() { alive.reset(); *stop = true; thread.quit(); thread.wait(); }
    };
    auto hold = std::make_shared<Hold>();
    auto *r = new Reading(path, hold->stop, [home, done = std::move(done), here = std::weak_ptr<int>(hold->alive)](const std::optional<SoundLook> &l) {
        QMetaObject::invokeMethod(home, [=] { if (here.lock()) done(l); }, Qt::QueuedConnection);
    });
    r->moveToThread(&hold->thread);
    QObject::connect(&hold->thread, &QThread::started, r, [r] { r->start(); });
    QObject::connect(&hold->thread, &QThread::finished, r, &QObject::deleteLater);
    hold->thread.setObjectName(QStringLiteral("Amvon looks at sound"));
    hold->thread.start(QThread::LowPriority);
    return hold;
}

} // namespace amvon
