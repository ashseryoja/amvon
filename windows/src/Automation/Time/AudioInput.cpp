#include "AudioInput.h"
#include <QAudioDevice>
#include <QAudioSource>
#include <QCoreApplication>
#include <QIODevice>
#include <QMediaDevices>
#include <QPermissions>
#include <QThread>

namespace amvon {

/// Lives on the thread of its own. The sound arrives through `writeData`.
class AudioInput::Listener : public QIODevice {
public:
    Listener(const QString &device, int channel, std::optional<Timecode::Rate> rate, std::function<void(const Timecode &)> found, std::function<void(const QString &)> failed) : device(device), channel(channel), rate(rate), found(std::move(found)), failed(std::move(failed)) {}
    void start()
    {
        QAudioDevice d;
        for (const auto &x : QMediaDevices::audioInputs()) if (QString::fromUtf8(x.id()) == device) d = x;
        if (d.isNull()) d = QMediaDevices::defaultAudioInput();
        if (d.isNull()) { failed({}); return; }
        format = d.preferredFormat();
        source = std::make_unique<QAudioSource>(d, format);
        decoder.emplace(format.sampleRate(), rate);
        connect(source.get(), &QAudioSource::stateChanged, this, [this, name = d.description()](QAudio::State s) { if (s == QAudio::StoppedState && source && source->error() != QAudio::NoError) failed(name); });
        open(QIODevice::WriteOnly);
        source->start(this);
        if (source->error() != QAudio::NoError) failed(d.description());
    }
    void stop()
    {
        if (!source) return;
        source->disconnect(this);
        source->stop();
        source.reset();
    }
protected:
    qint64 readData(char *, qint64) override { return -1; }
    qint64 writeData(const char *data, qint64 n) override
    {
        const int width = format.bytesPerSample(), step = format.bytesPerFrame();
        const int at = std::min(channel, format.channelCount() - 1) * width;
        samples.clear();
        for (qint64 i = 0; i + step <= n; i += step) samples.append(format.normalizedSampleValue(data + i + at));
        const auto frames = decoder->read(samples);
        if (!frames.isEmpty()) found(Timecode::fromCount(frames.last().timecode.count() + 1, frames.last().timecode.rate));
        return n;
    }
private:
    QString device;
    int channel;
    std::optional<Timecode::Rate> rate;
    std::function<void(const Timecode &)> found;
    std::function<void(const QString &)> failed;
    QAudioFormat format;
    std::unique_ptr<QAudioSource> source;
    std::optional<LtcDecoder> decoder;
    QList<float> samples;
};

QList<AudioInput::Device> AudioInput::all()
{
    QList<Device> l;
    for (const auto &d : QMediaDevices::audioInputs()) l.append({QString::fromUtf8(d.id()), d.description()});
    return l;
}
void AudioInput::askPermission(QObject *home, std::function<void(bool)> answer)
{
    const QMicrophonePermission p;
    switch (qApp->checkPermission(p)) {
    case Qt::PermissionStatus::Granted: answer(true); break;
    case Qt::PermissionStatus::Denied: answer(false); break;
    case Qt::PermissionStatus::Undetermined: qApp->requestPermission(p, home, [answer](const QPermission &r) { answer(r.status() == Qt::PermissionStatus::Granted); }); break;
    }
}
AudioInput::AudioInput(QObject *home, const QString &device, int channel, std::optional<Timecode::Rate> rate, std::function<void(const Timecode &)> found, std::function<void(const QString &)> failed) : thread(std::make_unique<QThread>())
{
    const std::weak_ptr<int> here = alive;
    listener = new Listener(device, channel, rate,
        [home, found, here](const Timecode &t) { QMetaObject::invokeMethod(home, [=] { if (here.lock()) found(t); }, Qt::QueuedConnection); },
        [home, failed, here](const QString &n) { QMetaObject::invokeMethod(home, [=] { if (here.lock()) failed(n); }, Qt::QueuedConnection); });
    listener->moveToThread(thread.get());
    thread->setObjectName(QStringLiteral("Amvon timecode"));
    QObject::connect(thread.get(), &QThread::started, listener, [l = listener] { l->start(); });
    thread->start(QThread::HighPriority);
}
AudioInput::~AudioInput()
{
    alive.reset();
    QMetaObject::invokeMethod(listener, [l = listener] { l->stop(); delete l; }, Qt::QueuedConnection);
    thread->quit();
    thread->wait();
}

} // namespace amvon
