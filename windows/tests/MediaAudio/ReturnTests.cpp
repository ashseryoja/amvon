#include "Bench.h"
#include "Render/FrameRenderer.h"
#include "Core/DayTime.h"
#include "Render/OutputView.h"

using namespace amvon;
using namespace amvon::tests;
using Phase = MediaPlayback::Phase;

/// A video that clears itself gives the screen back to what was there before.
class ReturnTests : public QObject {
    Q_OBJECT
    static MediaItem once(Bench &b, const QString &n, double seconds, MediaEnd end = MediaEnd::Clear) { return b.item(b.clip(n, seconds, QColor(20, 20, 230)), MediaItem::Kind::Video, [end](MediaItem &i) { apply(end, i); }); }
    static MediaItem loop(Bench &b, const QString &n = QStringLiteral("loop.mp4")) { return b.item(b.clip(n, 4)); }
private slots:
    void theBackgroundGoesOnWhereItWas()
    {
        Bench b;
        const auto bg = loop(b), clip = once(b, QStringLiteral("clip.mp4"), 1);
        b.bin({bg, clip});
        const auto first = b.start(bg);
        QVERIFY(first);
        pause(0.4);
        QCOMPARE(b.engine->video.back(), QString());
        QVERIFY(b.start(clip));
        QCOMPARE(b.engine->video.back(), QStringLiteral("loop"));
        QVERIFY(soon([&] { return first->phase() == Phase::Paused; }));
        const double place = first->position();
        QVERIFY(soon([&] { return b.now() == QStringLiteral("loop"); }));
        QCOMPARE(b.engine->picture(), first);
        QCOMPARE(b.live.media()->stamp, first->stamp);
        QVERIFY(soon([&] { return first->phase() == Phase::Playing && b.engine->video.back().isEmpty(); }));
        const double at = first->position();
        QVERIFY2(at > place - 0.05 && at < place + 0.5, qPrintable(QStringLiteral("at %1, stopped at %2").arg(at).arg(place)));
        QVERIFY(colour(first->feed).red() > 180);
        QVERIFY(soon([&] { return first->fadeLevel() == 1; }));
        const double p = first->position();
        pause(0.3);
        QVERIFY2(first->position() > p + 0.15, "it runs");
    }
    void severalInARowComeBackToTheFirst()
    {
        Bench b;
        const auto bg = loop(b), one = once(b, QStringLiteral("one.mp4"), 1.2), two = once(b, QStringLiteral("two.mp4"), 0.8);
        b.bin({bg, one, two});
        const auto first = b.start(bg);
        b.start(one); b.start(one); b.start(two);
        QCOMPARE(b.engine->video.back(), QStringLiteral("loop"));
        QVERIFY(soon([&] { return b.now() == QStringLiteral("loop"); }));
        QCOMPARE(b.engine->picture(), first);
        pause(1.2);
        QCOMPARE(b.now(), QStringLiteral("loop"));
    }
    void clearingMeansClearing()
    {
        Bench b;
        const auto bg = loop(b), clip = once(b, QStringLiteral("clip.mp4"), 0.6);
        b.bin({bg, clip});
        std::weak_ptr<MediaPlayback> first = b.start(bg);
        b.start(clip);
        b.context->commands()->run(Command::clear(OutputLayer::Media));
        QVERIFY(!b.live.media() && b.engine->video.back().isEmpty());
        pause(1);
        QVERIFY(!b.live.media());
        QVERIFY2(soon([&] { return first.expired(); }), "nothing stays loaded");
        b.start(clip);
        QVERIFY2(soon([&] { return !b.live.media(); }), "with nothing before it the screen is empty");
    }
    void theChoiceMayComeWhileItRuns()
    {
        Bench b;
        const auto bg = loop(b), clip = once(b, QStringLiteral("clip.mp4"), 1.2, MediaEnd::Loop);
        b.bin({bg, clip});
        b.start(bg);
        pause(0.7);
        const double place = b.engine->picture()->position();
        b.start(clip);
        QCOMPARE(b.engine->video.back(), QString());
        b.library.change({clip.id}, [](MediaItem &i) { apply(MediaEnd::Clear, i); });
        QCOMPARE(b.engine->video.back(), QStringLiteral("loop"));
        QVERIFY(soon([&] { return b.now() == QStringLiteral("loop") && b.engine->picture()->phase() == Phase::Playing; }));
        QVERIFY(std::abs(b.engine->picture()->position() - place) < 0.5);
    }
    void aPictureAndAPausedVideoComeBackAsTheyWere()
    {
        Bench b;
        const QString s = b.file(QStringLiteral("still.png"));
        make::picture(s, QColor(20, 230, 20));
        const auto still = b.item(s, MediaItem::Kind::Image), bg = loop(b), clip = once(b, QStringLiteral("clip.mp4"), 0.5);
        b.bin({still, bg, clip});
        b.start(still); b.start(clip);
        QVERIFY(soon([&] { return b.now() == QStringLiteral("still") && b.engine->picture()->phase() == Phase::Playing; }));
        QVERIFY(colour(b.engine->picture()->feed).green() > 200);
        const auto p = b.start(bg);
        QVERIFY(b.engine->perform({PlaybackAction::Kind::Pause, 0}, OutputLayer::Media));
        const double place = p->position();
        b.start(clip);
        QVERIFY(soon([&] { return b.now() == QStringLiteral("loop"); }));
        pause(0.3);
        QCOMPARE(p->phase(), Phase::Paused);
        QVERIFY(std::abs(p->position() - place) < 0.01);
    }
    void aListThatRunsThroughComesBackToWhatWasBeforeIt()
    {
        Bench b;
        const auto bg = loop(b), one = once(b, QStringLiteral("one.mp4"), 0.8, MediaEnd::Next), two = once(b, QStringLiteral("two.mp4"), 0.8);
        b.bin({bg}); b.bin({one, two});
        b.start(bg); b.start(one);
        QVERIFY(soon([&] { return b.now() == QStringLiteral("two"); }));
        QVERIFY(soon([&] { return b.now() == QStringLiteral("loop"); }));
        pause(1.2);
        QCOMPARE(b.now(), QStringLiteral("loop"));
    }
    void slidesMeanwhile()
    {
        Bench b;
        const auto bg = loop(b);
        auto clip = once(b, QStringLiteral("clip.mp4"), 3);
        clip.isForeground = true;
        b.bin({bg, clip});
        auto *c = b.context->commands();
        auto *d = b.context->documents()->create(QStringLiteral("Song"), b.workspace->libraries().first());
        QVERIFY(d);
        d->edit(QStringLiteral("Fill"), [&](ProPresentation &p) {
            QList<ProCue> cues{ProCue::blank({1920, 1080}), ProCue::blank({1920, 1080})};
            auto a = cues[0].actions();
            a.append(actions::startMedia(bg, {64, 36}));
            cues[0].setActions(a);
            p.cues = cues;
            ProGroup g(QStringLiteral("G"), ProColor(1, 1, 1));
            QStringList ids;
            for (const auto &q : cues) ids.append(q.id());
            g.setCueIDs(ids);
            p.groups = {g};
        });
        for (const int i : {1, 0}) {
            c->show(d->content().cues[0].id(), d);
            QVERIFY(soon([&] { return b.engine->picture() && b.engine->picture()->phase() == Phase::Playing && b.now() == QStringLiteral("loop"); }));
            const auto first = b.engine->picture();
            const auto stamp = b.live.media()->stamp;
            b.start(clip);
            QVERIFY(!b.live.slide());
            c->show(d->content().cues[i].id(), d);
            QVERIFY(b.live.slide() && b.live.slide()->index == i);
            QCOMPARE(b.live.media()->stamp, stamp);
            QCOMPARE(b.engine->picture(), first);
        }
    }
    void announcementsHaveTheirOwn()
    {
        Bench b;
        const QString s = b.file(QStringLiteral("news.png"));
        make::picture(s, QColor(20, 230, 20));
        const auto bg = loop(b), news = b.item(s, MediaItem::Kind::Image), clip = once(b, QStringLiteral("clip.mp4"), 0.6);
        b.bin({bg, news, clip});
        auto *c = b.context->commands();
        const auto main = b.start(bg);
        c->announce([&] { b.engine->play(news); });
        c->announce([&] { b.engine->play(clip); });
        QCOMPARE(b.live.announcementMedia()->item.name, QStringLiteral("clip"));
        QCOMPARE(b.engine->announcements.back(), QStringLiteral("news"));
        QCOMPARE(b.engine->video.back(), QString());
        QVERIFY(soon([&] { return b.live.announcementMedia() && b.live.announcementMedia()->item.name == QStringLiteral("news"); }));
        QCOMPARE(b.engine->picture(), main);
        QCOMPARE(main->phase(), Phase::Playing);
    }
    void backAtOnce()
    {
        Bench b;
        const auto bg = loop(b), clip = once(b, QStringLiteral("clip.mp4"), 4);
        b.bin({bg, clip});
        const auto first = b.start(bg);
        b.start(clip);
        QVERIFY(b.engine->goBack(OutputLayer::Media));
        QCOMPARE(b.engine->picture(), first);
        QCOMPARE(b.now(), QStringLiteral("loop"));
        pause(0.8);
        QVERIFY2(first->phase() == Phase::Playing, "a pause that was planned no longer counts");
        QVERIFY(!b.engine->goBack(OutputLayer::Media));
        b.engine->play(clip);
        pause(0.05);
        QVERIFY(b.engine->goBack(OutputLayer::Media));
        pause(0.6);
        QCOMPARE(b.engine->picture(), first);
        QCOMPARE(first->phase(), Phase::Playing);
    }
    /// The whole way, to the light on a screen: red background, blue video, red again and still moving, never empty in between.
    void onTheScreen()
    {
        Bench b;
        const auto bg = loop(b), clip = once(b, QStringLiteral("clip.mp4"), 1);
        b.bin({bg, clip});
        FrameRenderer frames({192, 108});
        QVERIFY(frames.isReady());
        auto *out = new OutputView(frames.root());
        out->setScreen(b.workspace->screens.items().first().id);
        out->setSize({192, 108});
        const auto seen = [&] { out->refresh(true); const QImage i = frames.image(steadySeconds()); return i.pixelColor(96, 54); };
        // Ten looks a second are enough, and leave the computer to the tests that measure time.
        const auto until = [&](const std::function<bool(const QColor &)> &ok) { for (int i = 0; i < 60; ++i) { if (ok(seen())) return true; pause(0.1); } return false; };
        QVERIFY(b.start(bg));
        QVERIFY2(until([](const QColor &c) { return c.redF() > 0.7; }), "background");
        QVERIFY(b.start(clip));
        QVERIFY2(until([](const QColor &c) { return c.blueF() > 0.7; }), "video");
        double darkest = 1;
        QVERIFY2(until([&](const QColor &c) { darkest = std::min(darkest, double(std::max(c.redF(), c.blueF()))); return c.redF() > 0.7 && c.blueF() < 0.2; }), "background again");
        QVERIFY2(darkest > 0.3, qPrintable(QString::number(darkest)));
        QCOMPARE(b.now(), QStringLiteral("loop"));
        pause(0.5);
        const auto c = seen();
        QVERIFY(c.redF() > 0.7 && c.blueF() < 0.2);
        delete out;
    }
};
AMVON_TEST(ReturnTests)
#include "ReturnTests.moc"
