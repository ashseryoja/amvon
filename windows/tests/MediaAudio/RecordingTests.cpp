#include "Bench.h"
#include "MediaAudio/Engine/Recorder.h"
#include <QAudioBuffer>
#include <QAudioDecoder>
#include <QMediaPlayer>
#include <QVideoFrame>
#include <QVideoSink>

using namespace amvon;
using namespace amvon::tests;
using Phase = Recorder::Phase;

namespace {
/// What a player finds in a file.
struct Film {
    struct Shot { double time; QColor colour; };
    QList<Shot> shots;
    QSize size;
    double length = 0;
    bool hasSound = false;
    std::vector<float> sound;
};
Film readBack(const QString &path)
{
    Film f;
    QMediaPlayer p;
    QVideoSink s;
    p.setVideoSink(&s);
    QObject::connect(&s, &QVideoSink::videoFrameChanged, &s, [&](const QVideoFrame &v) {
        if (!v.isValid() || (!f.shots.isEmpty() && double(v.startTime()) / 1e6 <= f.shots.last().time)) return;
        const QImage i = v.toImage();
        f.size = i.size();
        f.shots.append({double(v.startTime()) / 1e6, i.pixelColor(i.width() / 2, i.height() / 2)});
    });
    p.setSource(QUrl::fromLocalFile(path));
    soon([&] { return p.mediaStatus() == QMediaPlayer::LoadedMedia || p.error(); });
    f.length = double(p.duration()) / 1000; f.hasSound = p.hasAudio();
    p.play();
    soon([&] { return p.mediaStatus() == QMediaPlayer::EndOfMedia || p.error(); }, f.length + 5);
    if (!f.hasSound) return f;
    QAudioDecoder d;
    QAudioFormat format;
    format.setSampleRate(48000); format.setChannelCount(1); format.setSampleFormat(QAudioFormat::Float);
    d.setAudioFormat(format);
    d.setSource(QUrl::fromLocalFile(path));
    bool over = false;
    QObject::connect(&d, &QAudioDecoder::bufferReady, &d, [&] { const auto b = d.read(); const auto *x = b.constData<float>(); f.sound.insert(f.sound.end(), x, x + b.sampleCount()); });
    QObject::connect(&d, &QAudioDecoder::finished, &d, [&] { over = true; });
    d.start();
    soon([&] { return over || d.error() != QAudioDecoder::NoError; }, 10);
    return f;
}
struct Studio : Bench {
    explicit Studio(const std::function<void(RecordingSettings &)> &change = {}, const ProSize &size = ProSize(640, 360))
    {
        auto l = workspace->screens.items();
        l[0].size = size;
        workspace->screens.set(l);
        engine->settings.edit([&](auto &s) { s.recording.folder = file("out"); if (change) change(s.recording); });
        live.setMediaTransition({Transition::Kind::Cut, 0});
    }
    Recorder &recorder() const { return *engine->recorder; }
    void record(bool on) const { context->commands()->run(Command::record(on)); }
};
}

/// An audience screen as a file, with what is heard.
class RecordingTests : public QObject {
    Q_OBJECT
private slots:
    /// Flash and beep come together once a second, so both can be found again in the recording.
    void recordsPictureAndSoundInStep()
    {
        Studio b;
        const QString clip = b.file("flash.mp4");
        QDir().mkpath(b.file(""));
        const auto lit = [](double t) { return std::fmod(t, 1.0) < 0.2; };
        QVERIFY(make::clip(clip, 5, [&](double t) { return lit(t) ? QColor(Qt::white) : QColor(Qt::red); }, [&](double t) { return lit(t) ? std::sin(t * 1000 * 2 * M_PI) * 0.6 : 0; }));
        QVERIFY(b.start(b.item(clip, MediaItem::Kind::Video, [](MediaItem &i) { i.scaling = MediaScaling::Stretch; i.playback = PlaybackMode::Stop; })));
        b.record(true);
        QVERIFY(b.live.isRecording() && b.recorder().phase() == Phase::Recording);
        QVERIFY(soon([&] { return b.recorder().elapsed() > 2.6; }));
        QVERIFY(b.recorder().freeBytes() > 0);
        const int dropped = b.recorder().dropped();
        const double told = b.recorder().elapsed();
        b.record(false);
        QVERIFY(soon([&] { return b.recorder().phase() == Phase::Idle; }));
        QVERIFY(!b.live.isRecording() && b.engine->notice() && b.engine->notice()->text.contains("saved"));
        const QString file = b.recorder().file();
        QCOMPARE(QFileInfo(file).suffix(), "mov");
        const auto r = readBack(file);
        QCOMPARE(r.size, QSize(640, 360));
        QVERIFY2(std::abs(r.length - told) < 0.35, qPrintable(QStringLiteral("%1 s long, %2 s were told").arg(r.length).arg(told)));
        QVERIFY2(double(r.shots.size() + dropped) > r.length * 30 * 0.9, qPrintable(QStringLiteral("%1 pictures, %2 dropped").arg(r.shots.size()).arg(dropped)));
        QVERIFY2(std::any_of(r.shots.begin(), r.shots.end(), [](const auto &s) { return s.colour.redF() > 0.85 && s.colour.greenF() < 0.15 && s.colour.blueF() < 0.15; }), "the red of the clip");
        // Where white begins, a beep must begin.
        QList<double> flashes, beeps;
        for (int i = 1; i < r.shots.size(); ++i) if (r.shots[i - 1].colour.greenF() < 0.5 && r.shots[i].colour.greenF() > 0.5) flashes.append(r.shots[i].time);
        double before = 1;
        for (size_t i = 0; i + 240 < r.sound.size(); i += 240) { const double now = loudness(r.sound, i, 240); if (before < 0.1 && now > 0.1) beeps.append(double(i) / 48000); before = now; }
        QVERIFY(flashes.size() >= 2);
        double worst = 0;
        for (const double f : flashes) { if (f < 0.3) continue; double off = 9; for (const double s : beeps) off = std::min(off, std::abs(s - f)); worst = std::max(worst, off); }
        QVERIFY2(worst < 0.07, qPrintable(QStringLiteral("beep and flash are %1 s apart").arg(worst)));
    }
    /// Small and large pictures use different tables of colours.
    void coloursSurvive_data() { QTest::addColumn<int>("height"); QTest::newRow("small") << 360; QTest::newRow("large") << 720; }
    void coloursSurvive()
    {
        QFETCH(int, height);
        Studio b([](RecordingSettings &r) { r.includesAudio = false; r.container = RecordingSettings::Container::Mp4; r.codec = MovieWriter::can(RecordingSettings::Codec::Hevc) ? RecordingSettings::Codec::Hevc : RecordingSettings::Codec::H264; }, ProSize(height * 16 / 9, height));
        QDir().mkpath(b.file(""));
        make::picture(b.file("g.png"), QColor(128, 128, 128), {640, 360});
        make::picture(b.file("o.png"), QColor(230, 120, 30), {640, 360});
        b.engine->play(b.item(b.file("g.png"), MediaItem::Kind::Image));
        QVERIFY(soon([&] { return b.engine->picture() && b.engine->picture()->feed->hasPicture(); }));
        b.record(true);
        QVERIFY(soon([&] { return b.recorder().elapsed() > 0.5; }));
        b.engine->play(b.item(b.file("o.png"), MediaItem::Kind::Image));
        QVERIFY(soon([&] { return b.recorder().elapsed() > 1.1; }));
        b.record(false);
        QVERIFY(soon([&] { return b.recorder().phase() == Phase::Idle; }));
        QCOMPARE(QFileInfo(b.recorder().file()).suffix(), "mp4");
        const auto r = readBack(b.recorder().file());
        QVERIFY(!r.hasSound && r.shots.size() > 20);
        const auto near_ = [](const QColor &c, const QColor &to) { return std::abs(c.red() - to.red()) < 9 && std::abs(c.green() - to.green()) < 9 && std::abs(c.blue() - to.blue()) < 9; };
        QVERIFY2(near_(r.shots[3].colour, QColor(128, 128, 128)), qPrintable(QStringLiteral("grey comes back as ") + r.shots[3].colour.name()));
        QVERIFY2(near_(r.shots.last().colour, QColor(230, 120, 30)), qPrintable(QStringLiteral("orange comes back as ") + r.shots.last().colour.name()));
    }
    void refusesWithoutScreenAndNamesFilesApart()
    {
        Studio b;
        auto l = b.workspace->screens.items();
        l.removeIf([](const auto &s) { return !s.isStage; });
        b.workspace->screens.set(l);
        b.record(true);
        QVERIFY(!b.live.isRecording() && b.engine->notice() && b.engine->notice()->isError);
        const auto now = QDateTime::currentDateTime();
        const QString one = Recorder::newFile(b.folder.path(), "mov", now);
        QFile f(one);
        QVERIFY(f.open(QIODevice::WriteOnly));
        QVERIFY(Recorder::newFile(b.folder.path(), "mov", now) != one);
    }
    /// The program is closed in the middle of it: the file is complete all the same.
    void aFileIsCompleteWhenTheProgramEnds()
    {
        QTemporaryDir f;
        QString file;
        {
            Studio b([&](RecordingSettings &r) { r.folder = f.path(); r.container = RecordingSettings::Container::Mp4; });
            b.record(true);
            QVERIFY(soon([&] { return b.recorder().elapsed() > 0.7; }));
            file = b.recorder().file();
        }
        const auto r = readBack(file);
        QVERIFY(r.length > 0.5 && r.shots.size() > 10);
    }
};
AMVON_TEST(RecordingTests)
#include "RecordingTests.moc"
