#include "VideoInputs.h"
#include <QAudioSource>
#include <QCamera>
#include <QMediaCaptureSession>
#include <QPainter>
#include <QPermissions>
#include <QSettings>
#include <QThread>
#include <QVideoFrame>
#include <QVideoSink>
#include <cmath>
#include <numbers>

namespace amvon {

bool privacy::denies(const QString &what)
{
#ifdef Q_OS_WIN
    // Two switches lie above each other: the camera at all, and programs that do not come from the store.
    const QString in = QStringLiteral("\\Software\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\") + what;
    for (const auto *root : {"HKEY_CURRENT_USER", "HKEY_LOCAL_MACHINE"})
        for (const auto *end : {"", "\\NonPackaged"})
            if (QSettings(QLatin1String(root) + in + QLatin1String(end), QSettings::NativeFormat).value(QStringLiteral("Value")).toString() == QStringLiteral("Deny")) return true;
#else
    Q_UNUSED(what)
#endif
    return false;
}

// MARK: Devices

CaptureDevices::CaptureDevices()
{
    connect(&watch, &QMediaDevices::videoInputsChanged, this, &CaptureDevices::changed);
    connect(&watch, &QMediaDevices::audioInputsChanged, this, &CaptureDevices::changed);
}
QList<CaptureDevices::Device> CaptureDevices::video() const { QList<Device> r; for (const auto &d : QMediaDevices::videoInputs()) r.append({QString::fromUtf8(d.id()), d.description()}); return r; }
QList<CaptureDevices::Device> CaptureDevices::audio() const { QList<Device> r; for (const auto &d : QMediaDevices::audioInputs()) r.append({QString::fromUtf8(d.id()), d.description()}); return r; }
std::optional<QCameraDevice> CaptureDevices::camera(const MediaItem &i)
{
    const auto all = QMediaDevices::videoInputs();
    for (const auto &d : all) if (QString::fromUtf8(d.id()) == i.path) return d;
    std::optional<QCameraDevice> named;
    for (const auto &d : all) if (d.description() == i.name) { if (named) return std::nullopt; named = d; }
    return named;
}
bool CaptureDevices::isConnected(const MediaItem &i) const { return i.path == InputSession::patternID || i.path == InputSession::browserPath || camera(i); }

// MARK: What brings the pictures

/// A camera and the sound that belongs to it, on a thread of their own: opening one may take a second.
class InputSession::Capture : public QObject {
public:
    std::function<void(const QString &)> fail;
    Capture(std::shared_ptr<SurfaceFeed> f, std::shared_ptr<SoundStream> s, const QString &name) : feed(std::move(f)), stream(std::move(s)), name(name) {}
    void open(const QCameraDevice &d)
    {
        camera = new QCamera(d, this);
        session = new QMediaCaptureSession(this);
        sink = new QVideoSink(this);
        if (const auto f = best(d.videoFormats()); !f.isNull()) camera->setCameraFormat(f);
        connect(sink, &QVideoSink::videoFrameChanged, sink, [this](const QVideoFrame &f) {
            if (!f.isValid()) return;
            if (!isSeen.exchange(true)) QMetaObject::invokeMethod(feed.get(), [fd = feed, s = QSizeF(f.surfaceFormat().viewport().size())] { fd->setSize(s); }, Qt::QueuedConnection);
            feed->push(0, f);
        }, Qt::DirectConnection);
        connect(camera, &QCamera::errorOccurred, this, [this](QCamera::Error e, const QString &) { if (e != QCamera::NoError) end(); });
        session->setCamera(camera);
        session->setVideoSink(sink);
        camera->start();
        if (!camera->isActive()) { end(); return; }
        // Some cards answer, and then send nothing.
        QTimer::singleShot(8000, this, [this] { if (!isSeen) { if (fail) fail(QStringLiteral("“%1” sends no picture. Another program may hold it, or nothing is plugged into it.").arg(name)); } });
    }
    void listen(const QByteArray &id)
    {
        if (source) { source->stop(); source->deleteLater(); source = nullptr; }
        if (id.isEmpty()) return;
        for (const auto &d : QMediaDevices::audioInputs()) {
            if (d.id() != id) continue;
            QAudioFormat f = d.preferredFormat();
            f.setSampleFormat(QAudioFormat::Float);
            QAudioFormat mine = f;
            mine.setSampleRate(sound::rate); mine.setChannelConfig(QAudioFormat::ChannelConfigStereo);
            if (d.isFormatSupported(mine)) f = mine;
            source = new QAudioSource(d, f, this);
            source->setBufferFrameCount(f.sampleRate() / 50);
            stream->restart();
            clock.prepare(sound::rate); smooth = 0;
            source->start([this, f](QSpan<const float> s) {
                const auto b = converter.convert(QAudioBuffer(QByteArray(reinterpret_cast<const char *>(s.data()), s.size() * qsizetype(sizeof(float))), f));
                // The clock of the microphone and ours run a little apart; over an hour that would become an echo.
                clock.feed(b.data(), int(b.size() / 2));
                const double there = double(stream->waiting()) / sound::rate;
                smooth += (there - 0.02 - smooth) * 0.01;
                const double drift = std::clamp(smooth * 0.05, -0.003, 0.003);
                const int n = std::max(0, int((clock.waiting() - 17) / (1 + std::max(0.0, drift))));
                out.resize(size_t(n) * 2);
                if (n > 0 && clock.make(out.data(), n, drift)) stream->push(out.data(), n);
            });
            return;
        }
    }
private:
    void end()
    {
        if (!fail) return;
        fail(privacy::denies(QStringLiteral("webcam")) ? QStringLiteral("Windows does not let Amvon use the camera. Allow it in Settings, Privacy, Camera, for desktop apps too.") : QStringLiteral("“%1” is in use by another program or cannot be read.").arg(name));
        fail = {};
    }
    std::shared_ptr<SurfaceFeed> feed;
    std::shared_ptr<SoundStream> stream;
    const QString name;
    QCamera *camera = nullptr;
    QMediaCaptureSession *session = nullptr;
    QVideoSink *sink = nullptr;
    QAudioSource *source = nullptr;
    SoundConverter converter;
    Resampler clock;
    std::vector<float> out;
    double smooth = 0;
    std::atomic<bool> isSeen = false;
};

/// A moving test picture drawn here, for checking outputs without a camera.
class InputSession::Pattern : public QObject {
public:
    explicit Pattern(std::shared_ptr<SurfaceFeed> f) : feed(std::move(f)) {}
    void start()
    {
        QMetaObject::invokeMethod(feed.get(), [f = feed] { f->setSize(QSizeF(1280, 720)); }, Qt::QueuedConnection);
        ground = QImage(1280, 720, QImage::Format_RGB32);
        QPainter p(&ground);
        const QColor bars[] = {QColor(191, 191, 191), QColor(191, 191, 0), QColor(0, 191, 191), QColor(0, 191, 0), QColor(191, 0, 191), QColor(191, 0, 0), QColor(0, 0, 191)};
        for (int i = 0; i < 7; ++i) p.fillRect(QRectF(i * 1280.0 / 7, 0, 1280.0 / 7 + 1, 570), bars[i]);
        for (int i = 0; i < 16; ++i) { const int v = i * 17; p.fillRect(QRectF(i * 80, 570, 81, 150), QColor(v, v, v)); }
        p.setPen(QPen(QColor(255, 255, 255, 128), 2));
        p.drawRect(QRectF(64, 36, 1152, 648));
        p.end();
        auto *t = new QTimer(this);
        t->setTimerType(Qt::PreciseTimer);
        connect(t, &QTimer::timeout, this, [this] { draw(); });
        t->start(33);
        draw();
    }
private:
    void draw()
    {
        const double t = hostNow();
        QImage i = ground;
        QPainter p(&i);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(QRectF(std::fmod(t, 4) / 4 * 1272, 0, 8, 720), QColor(255, 255, 255, 230));
        p.setPen(QPen(QColor(255, 255, 255, 230), 6));
        const double a = std::fmod(t, 1) * 2 * std::numbers::pi - std::numbers::pi / 2;
        const QPointF m(640, 360);
        p.drawEllipse(m, 90, 90);
        p.drawLine(m, m + QPointF(std::cos(a), std::sin(a)) * 80);
        p.end();
        feed->push(0, QVideoFrame(i));
    }
    std::shared_ptr<SurfaceFeed> feed;
    QImage ground;
};

// MARK: One input

InputSession::InputSession(const MediaItem &i, Mixer *m) : feed(SurfaceFeed::make(i)), item_(i), mixer(m)
{
    // A page of another shape leaves room at its sides. The background must not look through there.
    feed->opaque = i.path == browserPath;
    connect(&watch, &QMediaDevices::videoInputsChanged, this, [this] {
        if (isStopped || !thread || item_.path == patternID) return;
        const bool there = CaptureDevices::camera(item_).has_value();
        if (!there && phase_ == Phase::Running) { isLost = true; close(); set(Phase::Failed, QStringLiteral("“%1” was disconnected.").arg(item_.name)); }
    });
    connect(&watch, &QMediaDevices::videoInputsChanged, this, [this] { if (!isStopped && isLost && CaptureDevices::camera(item_)) { isLost = false; open(); } });
}
void InputSession::start()
{
    if (item_.path == browserPath) { set(Phase::Running); return; }
    if (item_.path == patternID) { open(); return; }
    if (!CaptureDevices::camera(item_)) { set(Phase::Failed, QStringLiteral("“%1” is not connected.").arg(item_.name)); return; }
    // Checks run beside somebody's work: they never switch a camera on.
    if (mixer->isSilent()) { set(Phase::Failed, QStringLiteral("Cameras stay off while Amvon is silent.")); return; }
    qApp->requestPermission(QCameraPermission{}, this, [this](const QPermission &p) {
        if (isStopped) return;
        if (p.status() != Qt::PermissionStatus::Granted) { set(Phase::Failed, QStringLiteral("Amvon may not use the camera. Allow it in the privacy settings of this computer.")); return; }
        open();
    });
}
void InputSession::open()
{
    close();
    thread = new QThread;
    thread->setObjectName(QStringLiteral("Amvon input"));
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    if (item_.path == patternID) {
        auto *p = new Pattern(feed);
        worker = p;
        p->moveToThread(thread);
        connect(thread, &QThread::started, p, [p] { p->start(); });
    } else {
        const auto d = CaptureDevices::camera(item_);
        if (!d) { delete std::exchange(thread, nullptr); set(Phase::Failed, QStringLiteral("“%1” is not connected.").arg(item_.name)); return; }
        stream = std::make_shared<SoundStream>();
        auto *c = new Capture(feed, stream, item_.name);
        worker = c;
        c->fail = [self = QPointer(this), t = ++turn](const QString &why) { QMetaObject::invokeMethod(qApp, [self, t, why] { if (self && self->turn == t && !self->isStopped) { self->close(); self->set(Phase::Failed, why); } }, Qt::QueuedConnection); };
        c->moveToThread(thread);
        connect(thread, &QThread::started, c, [c, d = *d] { c->open(d); });
    }
    connect(thread, &QThread::finished, worker, &QObject::deleteLater);
    thread->start();
    set(Phase::Running);
    if (item_.path != patternID) connectSound();
}
void InputSession::connectSound()
{
    const auto id = item_.settings().audioDevice;
    if (!worker || item_.path == patternID || item_.path == browserPath) return;
    if (!id) { if (voice) { voice->finish(); voice.reset(); } QMetaObject::invokeMethod(worker, [w = static_cast<Capture *>(worker)] { w->listen({}); }, Qt::QueuedConnection); return; }
    qApp->requestPermission(QMicrophonePermission{}, this, [this, id = *id](const QPermission &p) {
        if (isStopped || !worker || p.status() != Qt::PermissionStatus::Granted) return;
        if (!voice) {
            voice = std::make_shared<Voice>(stream);
            voice->setDevice(device); voice->setGain(item_.volume * level); voice->run(true);
            mixer->add(voice);
        }
        QMetaObject::invokeMethod(worker, [w = static_cast<Capture *>(worker), id = id.toUtf8()] { w->listen(id); }, Qt::QueuedConnection);
    });
}
void InputSession::update(const MediaItem &i)
{
    const bool sound = item_.settings().audioDevice != i.settings().audioDevice;
    item_ = i;
    feed->update(i);
    setLevel(level);
    if (sound && phase_ == Phase::Running) connectSound();
}
void InputSession::setLevel(double l) { level = l; if (voice) voice->setGain(item_.volume * l); }
void InputSession::setDevice(const QByteArray &d) { device = d; if (voice) voice->setDevice(d); }
void InputSession::close()
{
    if (voice) { voice->finish(); voice.reset(); }
    if (thread) thread->quit();
    thread = nullptr; worker = nullptr;
}
void InputSession::stop() { if (isStopped) return; isStopped = true; ++turn; close(); }
QCameraFormat InputSession::best(const QList<QCameraFormat> &all)
{
    QCameraFormat r;
    double top = -1;
    for (const auto &f : all) {
        const double lines = f.resolution().height(), rate = std::min(60.0f, f.maxFrameRate());
        if (f.isNull() || lines <= 0) continue;
        // Up to full HD more lines are better; beyond, every line costs without being seen. Below 25 pictures a second it stutters.
        double score = lines <= 1080 ? lines : 1080 - (lines - 1080) * 0.4;
        score += std::min(rate, 30.0) * 4 + std::max(0.0, rate - 30);
        if (rate < 24.5) score -= 700;
        // Uncompressed pictures, where the choice is free.
        if (f.pixelFormat() == QVideoFrameFormat::Format_Jpeg) score -= 5;
        if (score > top) { top = score; r = f; }
    }
    return r;
}

} // namespace amvon
