#include "MediaAudio/Engine/Playback.h"
#include "Support.h"

using namespace amvon;
using namespace amvon::tests;
using Phase = MediaPlayback::Phase;

/// Grey tells the time: what is on the screen is measured, not what the player says.
class PlaybackTests : public QObject {
    Q_OBJECT
    QTemporaryDir dir;
    Mixer mixer{true};
    std::unique_ptr<QTimer> clock;
    QList<MediaPlayback *> all;
    QString video, tone;
    static QColor grey(double t, double length) { const int v = int(20 + 200 * t / length); return QColor(v, v, v); }
    static double value(const SurfaceFeed &f) { const QImage i = f.shown(); return i.isNull() ? -1 : qGray(i.pixel(i.width() / 2, i.height() / 2)); }
    std::unique_ptr<MediaPlayback> play(MediaItem i, bool autoplay = true)
    {
        auto p = std::make_unique<MediaPlayback>(LiveMedia{i}, &mixer, autoplay);
        all.append(p.get());
        connect(p.get(), &QObject::destroyed, this, [this, x = p.get()] { all.removeAll(x); });
        p->load(i.path);
        return p;
    }
    MediaItem clip(PlaybackMode m = PlaybackMode::Loop) { MediaItem i(QStringLiteral("clip"), video, MediaItem::Kind::Video); i.playback = m; return i; }
private slots:
    void initTestCase()
    {
        video = dir.filePath(QStringLiteral("clip.mp4")); tone = dir.filePath(QStringLiteral("tone.wav"));
        QVERIFY(make::clip(video, 2, [](double t) { return grey(t, 2); }, [](double t) { return 0.4 * std::sin(t * 400 * 2 * M_PI); }));
        make::tone(tone, 1, 200);
        clock = std::make_unique<QTimer>();
        connect(clock.get(), &QTimer::timeout, this, [this] { const auto l = all; for (auto *p : l) if (all.contains(p)) p->tick(hostNow()); });
        clock->start(20);
    }
    void cleanupTestCase() { ReelSource::finishAll(); QCOMPARE(ReelSource::players(), 0); }

    void aVideoPlaysHoldsAndPlaysAgain()
    {
        auto p = play(clip(PlaybackMode::Stop));
        int ends = 0;
        p->onEnd = [&](bool early) { ends += !early; return false; };
        QVERIFY(soon([&] { return p->phase() == Phase::Playing; }));
        QVERIFY(std::abs(*p->duration() - 2) < 0.08);
        QCOMPARE(p->feed->size(), QSizeF(320, 180));
        QVERIFY(soon([&] { return p->position() > 1; }));
        QVERIFY2(std::abs(value(*p->feed) - (20 + 100 * p->position())) < 14, qPrintable(QStringLiteral("%1 at %2").arg(value(*p->feed)).arg(p->position())));
        QVERIFY(soon([&] { return p->phase() == Phase::Ended; }));
        QCOMPARE(ends, 1);
        // The last picture stays.
        pause(0.2);
        QVERIFY2(value(*p->feed) > 205, qPrintable(QString::number(value(*p->feed))));
        p->play();
        QCOMPARE(p->phase(), Phase::Playing);
        QVERIFY(soon([&] { return p->position() > 0.2 && p->position() < 0.8 && value(*p->feed) < 110; }, 2));
    }
    void loopsOfTheWholeFileHaveNoGap()
    {
        auto p = play(clip());
        QVERIFY(soon([&] { return p->phase() == Phase::Playing; }));
        QVERIFY(soon([&] { return p->position() > 0.5; }));
        const qint64 from = p->feed->frames(); const double t = hostNow();
        Ear ear(mixer);
        QVERIFY(soon([&] { return hostNow() - t > 4.3; }));
        const double rate = double(p->feed->frames() - from) / (hostNow() - t);
        QVERIFY2(std::abs(rate - 30) < 1.5, qPrintable(QString::number(rate)));
        const auto s = ear.left();
        for (size_t i = 0; i + 960 < s.size(); i += 960) QVERIFY2(loudness(s, i, 960) > 0.1, qPrintable(QStringLiteral("silent at %1").arg(double(i) / 48000)));
        QCOMPARE(ReelSource::players(), 1);
    }
    void aLoopInsideTheFileKeepsToItsPart()
    {
        auto i = clip(); i.inPoint = 0.5; i.outPoint = 1.2;
        auto p = play(i);
        QVERIFY(soon([&] { return p->phase() == Phase::Playing; }));
        const double t = hostNow();
        double low = 999, high = 0, worst = 0, last = hostNow(); qint64 n = p->feed->frames();
        while (hostNow() - t < 2.6) {
            QTest::qWait(4);
            const double v = value(*p->feed); low = std::min(low, v); high = std::max(high, v);
            if (p->feed->frames() != n) { worst = std::max(worst, hostNow() - last); last = hostNow(); n = p->feed->frames(); }
        }
        QVERIFY2(low > 62 && low < 85, qPrintable(QString::number(low)));
        QVERIFY2(high > 128 && high < 148, qPrintable(QString::number(high)));
        QVERIFY2(worst < 0.09, qPrintable(QString::number(worst)));
        QVERIFY(p->position() >= 0.45 && p->position() <= 1.21);
    }
    void aLoopDissolvesIntoItself()
    {
        auto i = clip(); i.editSettings([](auto &o) { o.softLoop = 0.5; });
        auto p = play(i);
        QVERIFY(soon([&] { return p->phase() == Phase::Playing; }));
        QVERIFY(p->feed->isDouble());
        QVERIFY(soon([&] { return p->feed->blendNow() < 0.9; }, 3));
        const int top = p->feed->top();
        QVERIFY(soon([&] { return p->feed->blendNow() >= 1; }, 2));
        QVERIFY2(p->position() > 0.4 && p->position() < 0.8, qPrintable(QString::number(p->position())));
        QVERIFY(soon([&] { return p->feed->top() != top; }, 3));
    }
    void loopsCanBeCounted()
    {
        auto i = clip(); i.inPoint = 0.2; i.outPoint = 0.7; i.editSettings([](auto &o) { o.loopCount = 3; });
        auto p = play(i);
        int ends = 0; p->onEnd = [&](bool) { ++ends; return false; };
        QVERIFY(soon([&] { return p->phase() == Phase::Playing; }));
        const double t = hostNow();
        QVERIFY(soon([&] { return p->phase() == Phase::Ended; }, 4));
        QVERIFY2(std::abs(hostNow() - t - 1.5) < 0.2, qPrintable(QString::number(hostNow() - t)));
        QCOMPARE(ends, 1);
        // The same for sound, where it is exact. The last of the video is still on its way to the ears.
        pause(0.1);
        MediaItem a(QStringLiteral("a"), tone, MediaItem::Kind::Audio); a.playback = PlaybackMode::Loop; a.editSettings([](auto &o) { o.loopCount = 2; });
        auto q = play(a);
        Ear ear(mixer);
        QVERIFY(soon([&] { return q->phase() == Phase::Ended; }, 4));
        const auto s = ear.left();
        size_t e = s.size(); while (e > 0 && s[e - 1] == 0) --e;
        QVERIFY2(std::abs(double(e - begin(s)) - 96000) < 700, qPrintable(QString::number(double(e - begin(s)))));
    }
    void aWholeLoopStopsWhenItIsTold()
    {
        auto p = play(clip());
        QVERIFY(soon([&] { return p->phase() == Phase::Playing && p->position() > 1.2; }));
        auto i = p->item(); i.playback = PlaybackMode::Stop; p->update(i);
        const double t = hostNow();
        QVERIFY(soon([&] { return p->phase() == Phase::Ended; }, 3));
        QVERIFY2(hostNow() - t < 1.2, qPrintable(QString::number(hostNow() - t)));
        pause(0.3);
        QVERIFY(value(*p->feed) > 200);
    }
    void pausesAndJumps()
    {
        auto p = play(clip(), false);
        QVERIFY(soon([&] { return p->phase() == Phase::Paused; }));
        QVERIFY(soon([&] { return p->feed->hasPicture(); }));
        QVERIFY(value(*p->feed) < 30);
        // Dragging: many places, the last one counts.
        for (double t = 0.1; t < 1.5; t += 0.05) { p->seek(t); QTest::qWait(2); }
        p->seek(1.5);
        QCOMPARE(p->position(), 1.5);
        QVERIFY2(soon([&] { return std::abs(value(*p->feed) - 170) < 8; }, 2), qPrintable(QString::number(value(*p->feed))));
        QVERIFY(std::abs(p->position() - 1.5) < 0.05);
        pause(0.2);
        QVERIFY(std::abs(p->position() - 1.5) < 0.05);
        p->seek(0.4); p->play();
        QVERIFY(soon([&] { return p->position() > 0.7; }, 2));
        QVERIFY(std::abs(value(*p->feed) - (20 + 100 * p->position())) < 14);
        p->pause();
        const double at = p->position(); pause(0.25);
        QVERIFY(std::abs(p->position() - at) < 0.06);
        p->play(); pause(0.3);
        QVERIFY2(std::abs(p->position() - at - 0.3) < 0.12, qPrintable(QString::number(p->position() - at)));
    }
    void markersRunOnce()
    {
        auto i = clip(PlaybackMode::Stop);
        i.editSettings([](auto &o) { for (double t : {0.0, 0.6, 1.9}) { MediaMarker m; m.time = t; o.markers.append(m); } });
        auto p = play(i);
        QList<double> seen; p->onMarker = [&](const MediaMarker &m) { seen.append(m.time); };
        QVERIFY(soon([&] { return p->phase() == Phase::Ended; }, 5));
        QCOMPARE(seen, (QList<double>{0.0, 0.6, 1.9}));
    }
    void theNextOneIsOfferedEarly()
    {
        MediaItem a(QStringLiteral("a"), tone, MediaItem::Kind::Audio); a.playback = PlaybackMode::Next;
        auto p = play(a);
        p->lead = [] { return 0.3; };
        double early = -1; int late = 0;
        p->onEnd = [&](bool e) { if (e) early = p->position(); else ++late; return false; };
        QVERIFY(soon([&] { return p->phase() == Phase::Ended; }, 4));
        QVERIFY2(early > 0.68 && early < 0.78, qPrintable(QString::number(early)));
        QCOMPARE(late, 1);
    }
    void stillsCountDownAndGifsMove()
    {
        const QString f = dir.filePath(QStringLiteral("p.png")); make::picture(f, Qt::red);
        MediaItem i(QStringLiteral("p"), f, MediaItem::Kind::Image); i.playback = PlaybackMode::Next; i.editSettings([](auto &o) { o.stillDuration = 0.6; });
        auto p = play(i);
        QVERIFY(soon([&] { return p->phase() == Phase::Playing; }));
        QCOMPARE(p->feed->shown().pixelColor(5, 5), QColor(Qt::red));
        pause(0.3); p->pause(); pause(0.6);
        QCOMPARE(p->phase(), Phase::Paused);
        p->play(); pause(0.15);
        QCOMPARE(p->phase(), Phase::Playing);
        QVERIFY(soon([&] { return p->phase() == Phase::Ended; }, 1));
        // Two pictures of one pixel each, written by hand: red and blue, 50 ms each.
        const QByteArray gif = QByteArray::fromHex("47494638396101000100800000ff00000000ff" "21ff0b4e45545343415045322e300301000000" "21f90400050000002c000000000100010000020244010021f90400050000002c00000000010001000002024c01003b");
        QFile g(dir.filePath(QStringLiteral("g.gif"))); QVERIFY(g.open(QIODevice::WriteOnly)); g.write(gif); g.close();
        auto q = play(MediaItem(QStringLiteral("g"), g.fileName(), MediaItem::Kind::Image));
        QVERIFY(soon([&] { return q->phase() == Phase::Playing; }));
        QSet<QRgb> seen;
        for (int k = 0; k < 60; ++k) { QTest::qWait(5); seen.insert(q->feed->shown().convertToFormat(QImage::Format_RGB32).pixel(0, 0)); }
        QCOMPARE(seen.size(), 2);
    }
    void whatCannotBePlayedSaysSo()
    {
        QFile bad(dir.filePath(QStringLiteral("bad.mp4"))); QVERIFY(bad.open(QIODevice::WriteOnly)); bad.write(QByteArray(4000, 3)); bad.close();
        auto a = play(MediaItem(QStringLiteral("a"), bad.fileName(), MediaItem::Kind::Video)), b = play(MediaItem(QStringLiteral("b"), dir.filePath(QStringLiteral("gone.mp4")), MediaItem::Kind::Video)), c = play(MediaItem(QStringLiteral("c"), bad.fileName(), MediaItem::Kind::Image)), d = play(MediaItem(QStringLiteral("d"), bad.fileName(), MediaItem::Kind::Audio));
        for (auto *p : {a.get(), b.get(), c.get(), d.get()}) QVERIFY2(soon([&] { return p->phase() == Phase::Failed; }), qPrintable(p->item().name));
        QCOMPARE(b->problem(), QStringLiteral("The file is missing."));
        QVERIFY(a->problem().contains(QStringLiteral("damaged")));
    }
    void onePlayerForManyOutputs()
    {
        QVideoSink sinks[4];
        auto p = play(clip());
        for (auto &s : sinks) p->feed->attach(0, &s);
        QVERIFY(soon([&] { return p->position() > 0.5; }));
        QCOMPARE(ReelSource::players(), 1);
        for (auto &s : sinks) QVERIFY(s.videoFrame().isValid() && s.videoFrame().startTime() == sinks[0].videoFrame().startTime());
        for (auto &s : sinks) p->feed->detach(&s);
    }
};
AMVON_TEST(PlaybackTests)
#include "PlaybackTests.moc"
