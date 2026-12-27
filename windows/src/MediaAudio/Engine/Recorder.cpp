#include "Recorder.h"
#include "Core/System.h"
#include "FilmCanvas.h"
#include "Render/OutputView.h"
#include "Sound.h"
#include <QAudioBufferInput>
#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QMediaCaptureSession>
#include <QMediaFormat>
#include <QMediaRecorder>
#include <QStorageInfo>
#include <QThread>
#include <QUrl>
#include <QVideoFrame>
#include <QVideoFrameInput>
#include <deque>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace amvon {

// MARK: The file

struct MovieWriter::Private {
    MovieWriter *owner;
    Plan plan;
    QThread thread;
    /// Lives on the thread and goes with it.
    QObject *home = nullptr;
    std::unique_ptr<QVideoFrameInput> pictures;
    std::unique_ptr<QAudioBufferInput> sounds;
    std::unique_ptr<QMediaCaptureSession> session;
    std::unique_ptr<QMediaRecorder> recorder;
    bool isFinishing = false, isTold = false;

    static QAudioFormat stereo() { QAudioFormat f; f.setSampleRate(sound::rate); f.setChannelCount(2); f.setSampleFormat(QAudioFormat::Float); return f; }
    static QMediaFormat format(RecordingSettings::Container c, RecordingSettings::Codec k)
    {
        QMediaFormat f(c == RecordingSettings::Container::Mov ? QMediaFormat::QuickTime : QMediaFormat::MPEG4);
        f.setVideoCodec(k == RecordingSettings::Codec::Hevc ? QMediaFormat::VideoCodec::H265 : QMediaFormat::VideoCodec::H264);
        return f;
    }
    void open()
    {
#ifdef Q_OS_WIN
        // For as long as this thread lives, the computer does not fall asleep.
        SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED);
#endif
        const auto &s = plan.settings;
        auto codec = s.usedCodec();
        if (codec == RecordingSettings::Codec::Hevc && !can(codec)) codec = RecordingSettings::Codec::H264;
        QVideoFrameFormat f(plan.size, QVideoFrameFormat::Format_NV12);
        f.setColorSpace(QVideoFrameFormat::ColorSpace_BT709); f.setColorTransfer(QVideoFrameFormat::ColorTransfer_BT709); f.setColorRange(QVideoFrameFormat::ColorRange_Video);
        f.setStreamFrameRate(s.frameRate);
        session = std::make_unique<QMediaCaptureSession>();
        recorder = std::make_unique<QMediaRecorder>();
        pictures = std::make_unique<QVideoFrameInput>(f);
        session->setVideoFrameInput(pictures.get());
        auto form = format(s.container, codec);
        if (s.includesAudio) { sounds = std::make_unique<QAudioBufferInput>(stereo()); session->setAudioBufferInput(sounds.get()); form.setAudioCodec(QMediaFormat::AudioCodec::AAC); recorder->setAudioBitRate(s.audioKilobits * 1000); recorder->setAudioSampleRate(sound::rate); recorder->setAudioChannelCount(2); }
        session->setRecorder(recorder.get());
        recorder->setMediaFormat(form);
        recorder->setVideoResolution(plan.size); recorder->setVideoFrameRate(s.frameRate);
        recorder->setEncodingMode(QMediaRecorder::AverageBitRateEncoding); recorder->setVideoBitRate(int(std::min(s.bitsPerSecond(plan.size), 2e9)));
        recorder->setOutputLocation(QUrl::fromLocalFile(plan.file));
        QObject::connect(recorder.get(), &QMediaRecorder::errorOccurred, home, [this](QMediaRecorder::Error, const QString &t) { fail(t); });
        QObject::connect(recorder.get(), &QMediaRecorder::recorderStateChanged, home, [this](QMediaRecorder::RecorderState st) {
            if (st == QMediaRecorder::StoppedState) { if (!isFinishing) fail(QStringLiteral("the file could not be written.")); QMetaObject::invokeMethod(home, [this] { close(); }, Qt::QueuedConnection); }
        });
        recorder->record();
        if (recorder->recorderState() == QMediaRecorder::RecordingState) emit owner->ready(); else if (!isTold) fail(QStringLiteral("the file could not be created."));
    }
    void fail(const QString &t) { if (isTold) return; isTold = true; emit owner->failed(t.isEmpty() ? QStringLiteral("the file could not be written.") : t); }
    void close() { recorder.reset(); session.reset(); pictures.reset(); sounds.reset(); emit owner->finished(); }
};
MovieWriter::MovieWriter(const Plan &p) : d(std::make_unique<Private>())
{
    d->owner = this; d->plan = p;
    d->thread.setObjectName(QStringLiteral("amvon.recorder"));
    d->home = new QObject;
    d->home->moveToThread(&d->thread);
    connect(&d->thread, &QThread::finished, d->home, [h = d->home] { delete h; }, Qt::DirectConnection);
    d->thread.start();
    QMetaObject::invokeMethod(d->home, [d = d.get()] { d->open(); }, Qt::QueuedConnection);
}
MovieWriter::~MovieWriter()
{
    if (d->thread.isRunning()) QMetaObject::invokeMethod(d->home, [d = d.get()] { d->isFinishing = d->isTold = true; d->recorder.reset(); d->session.reset(); d->pictures.reset(); d->sounds.reset(); }, Qt::BlockingQueuedConnection);
    d->thread.quit();
    d->thread.wait();
}
bool MovieWriter::give(const QVideoFrame &f) { return d->pictures && d->pictures->sendVideoFrame(f); }
bool MovieWriter::give(const float *s, int frames, qint64 at) { return !d->sounds || d->sounds->sendAudioBuffer(QAudioBuffer(QByteArray(reinterpret_cast<const char *>(s), qsizetype(frames) * 8), Private::stereo(), at * 1000000 / sound::rate)); }
void MovieWriter::finish()
{
    QMetaObject::invokeMethod(d->home, [d = d.get()] {
        d->isFinishing = true;
        if (d->recorder && d->recorder->recorderState() != QMediaRecorder::StoppedState) d->recorder->stop(); else d->close();
    }, Qt::QueuedConnection);
}
bool MovieWriter::can(RecordingSettings::Codec c)
{
    static std::mutex m;
    static QHash<int, bool> known;
    std::lock_guard l(m);
    if (const auto i = known.constFind(int(c)); i != known.constEnd()) return *i;
    const bool r = c != RecordingSettings::Codec::ProRes && QMediaFormat(QMediaFormat::MPEG4).supportedVideoCodecs(QMediaFormat::Encode).contains(Private::format({}, c).videoCodec());
    known.insert(int(c), r);
    return r;
}

// MARK: Sound of the recording

/// What the mixer plays, laid out from the first frame of the recording on.
struct Recorder::Sound {
    std::mutex m;
    std::vector<float> waiting;
    /// Counted from the first frame of the recording: where the next sample belongs, and the first one that waits.
    qint64 next = 0, first = 0;
    double begin = -1;
    std::shared_ptr<void> held;
    void take(const float *s, int n)
    {
        std::lock_guard l(m);
        if (begin < 0) return;
        // Videos hand over their sound a moment before it is heard, and it is mixed as much later.
        const qint64 at = std::llround((hostNow() - begin - SoundStream::hold) * sound::rate);
        if (at + n <= 0 && next == 0) return;
        // A pause of the mixer, or the time before its first sound.
        if (at > next + (next == 0 ? 0 : sound::rate / 5)) { waiting.resize(waiting.size() + size_t(at - next) * 2, 0.f); next = at; }
        waiting.insert(waiting.end(), s, s + n * 2);
        next += n;
    }
    std::pair<std::vector<float>, qint64> read(qint64 upTo)
    {
        std::lock_guard l(m);
        const qint64 n = std::clamp<qint64>(upTo - first, 0, qint64(waiting.size() / 2));
        std::pair<std::vector<float>, qint64> r{{waiting.begin(), waiting.begin() + n * 2}, first};
        waiting.erase(waiting.begin(), waiting.begin() + n * 2);
        first += n;
        return r;
    }
};
/// What the encoder did not take yet, for example while it starts.
struct Recorder::Pending {
    MovieWriter *writer = nullptr;
    std::shared_ptr<Sound> sound;
    std::deque<QVideoFrame> pictures;
    std::deque<std::pair<std::vector<float>, qint64>> sounds;
    std::atomic<int> lost{0};
    int frames = 0;
    void push()
    {
        while (!pictures.empty() && writer->give(pictures.front())) pictures.pop_front();
        // Enough for an encoder that takes half a second to start. More would only fill the memory.
        while (pictures.size() > 16) { pictures.pop_front(); ++lost; }
        while (!sounds.empty() && writer->give(sounds.front().first.data(), int(sounds.front().first.size() / 2), sounds.front().second)) sounds.pop_front();
    }
    void hear(qint64 upTo) { if (sound) if (auto s = sound->read(upTo); !s.first.empty()) sounds.push_back(std::move(s)); }
};

// MARK: The recorder

Recorder::Recorder(AppContext *c, SoundSource *s) : context(c), source(s) { clock.setInterval(250); connect(&clock, &QTimer::timeout, this, &Recorder::look); }
Recorder::~Recorder() { if (canvas) canvas->disconnect(this); if (writer) writer->disconnect(this); canvas.reset(); writer.reset(); }
qint64 Recorder::freeAt(const QString &path)
{
    QString p = path;
    while (!QFileInfo::exists(p)) { const QString up = QFileInfo(p).path(); if (up == p || up.isEmpty()) return -1; p = up; }
    return QStorageInfo(p).bytesAvailable();
}
QString Recorder::newFile(const QString &folder, const QString &ending, const QDateTime &now)
{
    const QString base = folder + QStringLiteral("/Amvon ") + now.toString(QStringLiteral("yyyy-MM-dd HH.mm.ss"));
    QString p = base + u'.' + ending;
    for (int n = 2; QFileInfo::exists(p); ++n) p = QStringLiteral("%1 %2.%3").arg(base).arg(n).arg(ending);
    return p;
}
void Recorder::setPhase(Phase p) { if (p == now) return; now = p; context->live()->setRecording(p == Phase::Recording); emit phaseChanged(); }
std::optional<QString> Recorder::start(const RecordingSettings &s)
{
    if (now != Phase::Idle) return std::nullopt;
    const ScreenSpec *screen = nullptr;
    const auto screens = context->workspace()->screens.items();
    for (const auto &x : screens) if (!x.isStage && (x.id == s.screen || !screen)) { const bool isIt = x.id == s.screen; screen = &x; if (isIt) break; }
    if (!screen) return QStringLiteral("There is no audience screen to record. Add one in the screen setup.");
    const QString folder = s.folderPath();
    if (!QDir().mkpath(folder)) return QStringLiteral("Recording stopped: the folder “%1” cannot be used.").arg(QDir::toNativeSeparators(folder));
    space = freeAt(folder);
    if (space >= 0 && space < stopBytes) return QStringLiteral("There is not enough free space to record. Free some or choose another folder.");
    const QSize size = s.size(screen->size);
    path = newFile(folder, json::name(s.container)); name = screen->name; trouble.clear();
    from = -1; time = 0; lost = 0; looks = 0; isDrawn = isOpen = isLow = false;
    bits = s.bitsPerSecond(size) + (s.includesAudio ? s.audioKilobits * 1000.0 : 0);
    writer = std::make_unique<MovieWriter>(MovieWriter::Plan{path, size, s});
    pending = std::make_shared<Pending>();
    pending->writer = writer.get();
    if (s.includesAudio && source) { sound = std::make_shared<Sound>(); pending->sound = sound; sound->held = source->listen([k = std::weak_ptr(sound)](const float *p, int n) { if (const auto x = k.lock()) x->take(p, n); }); }
    canvas = std::make_unique<FilmCanvas>(size, s.frameRate, FilmCanvas::Taker{[p = pending](const QVideoFrame &f, qint64) { p->pictures.push_back(f); }, [p = pending, this] {
        // Not behind the picture, or players would show it without its sound.
        if (++p->frames % 5 == 0) p->hear(qint64((hostNow() - from) * sound::rate));
        p->push();
    }});
    connect(writer.get(), &MovieWriter::ready, this, [this] { isOpen = true; begin(); });
    connect(writer.get(), &MovieWriter::failed, this, &Recorder::failed);
    connect(writer.get(), &MovieWriter::finished, this, &Recorder::close);
    connect(canvas.get(), &FilmCanvas::ready, this, [this, id = screen->id] {
        auto *v = new OutputView(canvas->root());
        v->setSize(canvas->root()->size());
        v->setScreen(id);
        v->refresh(false);
        isDrawn = true; begin();
    });
    connect(canvas.get(), &FilmCanvas::failed, this, [this] { failed(QStringLiteral("the graphics chip is not available.")); });
    connect(canvas.get(), &FilmCanvas::stopped, this, [this] {
        // Sound of the last moments is still on its way through the mix.
        QTimer::singleShot(120, this, [this] {
            if (!writer || !pending) return;
            pending->hear(qint64((until - from) * sound::rate));
            pending->push();
            writer->finish();
        });
    });
    setPhase(Phase::Recording);
    checkSpace();
    return std::nullopt;
}
/// Picture and encoder are there: from here on time counts.
void Recorder::begin()
{
    if (now != Phase::Recording || !isDrawn || !isOpen || from >= 0) return;
    from = hostNow() + 0.02;
    if (sound) { std::lock_guard l(sound->m); sound->begin = from; }
    canvas->start(from);
    clock.start();
}
void Recorder::look()
{
    if (now != Phase::Recording) return;
    time = std::max(0.0, hostNow() - from);
    emit elapsedChanged();
    if (const int l = canvas->missed() + pending->lost; l != lost) { lost = l; emit droppedChanged(); }
    if (++looks % 8 == 0) checkSpace();
}
void Recorder::checkSpace()
{
    space = freeAt(path);
    if (space >= 0) {
        // Warn below 5 GB or ten more minutes, whichever is larger.
        isLow = space < std::max(warnBytes, qint64(bits / 8 * 600));
        if (space < stopBytes) { if (onError) onError(QStringLiteral("The disk is almost full, so recording was stopped and saved.")); stop(); }
    }
    emit spaceChanged();
}
void Recorder::failed(const QString &why)
{
    if (now == Phase::Idle || !trouble.isEmpty()) return;
    trouble = why;
    if (onError) onError(QStringLiteral("Recording stopped: ") + why);
    stop();
}
void Recorder::stop()
{
    if (now != Phase::Recording) return;
    until = hostNow();
    clock.stop();
    time = from < 0 ? 0 : until - from;
    emit elapsedChanged();
    setPhase(Phase::Finishing);
    if (from < 0) { if (isOpen || !trouble.isEmpty()) writer->finish(); else connect(writer.get(), &MovieWriter::ready, this, [this] { writer->finish(); }); }
    else canvas->stop();
}
void Recorder::close()
{
    if (now == Phase::Idle) return;
    if (sound) sound->held.reset();
    canvas.reset(); writer.reset(); pending.reset(); sound.reset();
    if (now == Phase::Recording) until = hostNow();
    const bool isGood = trouble.isEmpty() && from >= 0 && QFileInfo(path).size() > 0;
    // Nothing was written: an empty file would only be in the way.
    if (QFileInfo(path).exists() && QFileInfo(path).size() == 0) QFile::remove(path);
    setPhase(Phase::Idle);
    if (isGood && onSaved) onSaved(path);
}
void Recorder::finishNow()
{
    if (now == Phase::Idle) return;
    QEventLoop loop;
    const auto c = connect(this, &Recorder::phaseChanged, &loop, [&] { if (now == Phase::Idle) loop.quit(); });
    // A disk that does not answer must not keep the program for ever.
    QTimer::singleShot(20000, &loop, &QEventLoop::quit);
    stop();
    if (now != Phase::Idle) loop.exec(QEventLoop::ExcludeUserInputEvents);
    disconnect(c);
}

} // namespace amvon
