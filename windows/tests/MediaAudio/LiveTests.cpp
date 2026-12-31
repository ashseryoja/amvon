#include "Bench.h"

using namespace amvon;
using namespace amvon::tests;
using Phase = MediaPlayback::Phase;

/// What a slide, a macro or a click in the bin does to what is on air.
class LiveTests : public QObject {
    Q_OBJECT
    static bool isBlue(const QColor &c) { return c.isValid() && c.blue() > 180 && c.red() < 80; }
    /// A presentation whose slides bring these files; nothing is a slide with only words.
    static PresentationDocument *slides(Bench &b, const QString &name, const QList<std::optional<MediaItem>> &media, bool announcement)
    {
        auto *d = b.context->documents()->create(name, b.workspace->libraries().first());
        d->edit(QStringLiteral("Fill"), [&](ProPresentation &p) {
            QList<ProCue> cues;
            QStringList ids;
            for (const auto &m : media) { auto q = ProCue::blank({1920, 1080}); if (m) { auto a = q.actions(); a.append(actions::startMedia(*m, {64, 36})); q.setActions(a); } cues.append(q); ids.append(q.id()); }
            p.cues = cues;
            ProGroup g(QStringLiteral("G"), ProColor(1, 1, 1));
            g.setCueIDs(ids);
            p.groups = {g};
            p.setAnnouncement(announcement);
        });
        return d;
    }
    static MediaItem picture(Bench &b, const QString &n, bool foreground = true) { const QString p = b.file(n); make::picture(p, QColor(20, 230, 20)); return b.item(p, MediaItem::Kind::Image, [foreground](MediaItem &i) { i.isForeground = foreground; }); }
private slots:
    void theBackgroundGoesOnBelowAnnouncements()
    {
        Bench b;
        const auto loop = b.item(b.clip(QStringLiteral("loop.mp4"), 2));
        b.bin({loop});
        auto *song = slides(b, QStringLiteral("Song"), {loop}, false), *news = slides(b, QStringLiteral("News"), {picture(b, QStringLiteral("one.png")), picture(b, QStringLiteral("two.png")), std::nullopt}, true);
        auto *c = b.context->commands();
        c->show(song->content().cues[0].id(), song);
        QVERIFY(soon([&] { return b.engine->picture() && b.engine->picture()->phase() == Phase::Playing; }));
        const auto main = b.engine->picture()->stamp;
        for (int i = 0; i < 2; ++i) {
            c->show(news->content().cues[i].id(), news);
            QVERIFY2(b.live.announcement() && b.live.announcement()->index == i, "its own words stay with the picture");
            QCOMPARE(b.live.announcementMedia()->item.name, (QStringList{QStringLiteral("one"), QStringLiteral("two")}[i]));
            QVERIFY(soon([&] { return b.engine->announced() && colour(b.engine->announced()->feed).green() > 200; }));
        }
        QVERIFY(b.engine->picture()->stamp == main && b.engine->picture()->phase() == Phase::Playing);
        QVERIFY(b.live.slide() && !b.live.media()->item.isForeground);
        QVERIFY(soon([&] { return b.engine->announcements.name() == QStringLiteral("two") && b.engine->video.name() == QStringLiteral("loop"); }));
        c->show(news->content().cues[2].id(), news);
        QVERIFY2(!b.live.announcementMedia(), "a slide of words follows the picture");
        QCOMPARE(b.live.media()->stamp, main);
        c->show(news->content().cues[0].id(), news);
        c->run(Command::clear(OutputLayer::Announcements));
        QVERIFY(!b.engine->announced());
        QCOMPARE(b.engine->picture()->stamp, main);
    }
    void anAnnouncedVideoIsSteeredAndEndsByItself()
    {
        Bench b;
        const QString f = b.clip(QStringLiteral("clip.mp4"), 0.6);
        auto *news = slides(b, QStringLiteral("News"), {b.item(f, MediaItem::Kind::Video, [](MediaItem &i) { i.isForeground = true; })}, true);
        b.bin({b.item(f, MediaItem::Kind::Video, [](MediaItem &i) { apply(MediaEnd::Clear, i); })});
        b.context->commands()->show(news->content().cues[0].id(), news);
        QVERIFY(soon([&] { return b.engine->announced() && b.engine->announced()->phase() == Phase::Playing; }));
        QVERIFY(!b.live.media());
        QVERIFY(b.context->playback->playback(OutputLayer::Announcements)->isPlaying);
        QVERIFY(!b.context->playback->playback(OutputLayer::Media));
        QVERIFY(soon([&] { return !b.live.announcementMedia(); }));
        QVERIFY(b.live.announcement());
    }
    void theSameBackgroundDoesNotStartOver()
    {
        Bench b;
        const auto i = b.item(b.clip(QStringLiteral("loop.mp4"), 2));
        b.bin({i});
        auto *c = b.context->commands();
        for (const bool announced : {false, true}) {
            auto *d = slides(b, announced ? QStringLiteral("News") : QStringLiteral("Song"), {i, i}, announced);
            const auto now = [&] { return announced ? b.live.announcementMedia() : b.live.media(); };
            c->show(d->content().cues[0].id(), d);
            QVERIFY(soon([&] { const auto p = announced ? b.engine->announced() : b.engine->picture(); return p && p->phase() == Phase::Playing; }));
            const auto s = now()->stamp;
            c->show(d->content().cues[1].id(), d);
            QCOMPARE(now()->stamp, s);
        }
        const auto s = b.live.media()->stamp;
        b.engine->play(i);
        QVERIFY2(b.live.media()->stamp != s, "a click in the bin starts it again");
    }
    void aChoiceReachesWhatIsOnAir()
    {
        Bench b;
        const auto i = b.item(b.clip(QStringLiteral("clip.mp4"), 0.6));
        b.bin({i});
        QVERIFY(b.start(i));
        const auto s = b.live.media()->stamp;
        b.library.change({i.id}, [](MediaItem &x) { apply(MediaEnd::Hold, x); x.scaling = MediaScaling::Stretch; });
        QCOMPARE(b.live.media()->item.scaling, MediaScaling::Stretch);
        QVERIFY2(b.live.media()->stamp == s, "without starting over");
        QVERIFY(soon([&] { return b.engine->picture()->phase() == Phase::Ended; }));
        QVERIFY(b.live.media());
    }
    void nextPlaysTheFollowingItem()
    {
        Bench b;
        const auto one = b.item(b.clip(QStringLiteral("one.mp4"), 0.8), MediaItem::Kind::Video, [](MediaItem &i) { i.playback = PlaybackMode::Next; });
        const auto two = b.item(b.clip(QStringLiteral("two.mp4"), 1, QColor(20, 20, 230)), MediaItem::Kind::Video, [](MediaItem &i) { i.playback = PlaybackMode::Stop; });
        b.bin({one, two});
        QVERIFY(b.start(one));
        QVERIFY(soon([&] { return b.now() == QStringLiteral("two") && b.engine->picture()->phase() == Phase::Playing; }));
        QVERIFY(soon([&] { return b.engine->picture()->phase() == Phase::Ended; }));
        QVERIFY2(isBlue(colour(b.engine->picture()->feed)), "the last picture stays");
        QCOMPARE(b.now(), QStringLiteral("two"));
    }
    void picturesFollowEachOtherToo()
    {
        Bench b;
        auto one = picture(b, QStringLiteral("one.png"), false), two = picture(b, QStringLiteral("two.png"), false);
        one.playback = PlaybackMode::Next;
        one.editSettings([](auto &s) { s.stillDuration = 0.5; });
        b.bin({one, two});
        b.engine->play(one);
        QCOMPARE(b.now(), QStringLiteral("one"));
        QVERIFY(soon([&] { return b.now() == QStringLiteral("two"); }));
    }
    void tracksCrossfadeAndQueue()
    {
        Bench b;
        b.engine->settings.edit([](auto &s) { s.crossfade = 0.6; });
        const auto next = [](MediaItem &i) { i.playback = PlaybackMode::Next; };
        const auto one = b.item(b.tone(QStringLiteral("one.wav"), 2, 440, 0.2), MediaItem::Kind::Audio, next), two = b.item(b.tone(QStringLiteral("two.wav"), 2, 660, 0.2), MediaItem::Kind::Audio, next), three = b.item(b.tone(QStringLiteral("three.wav"), 5, 880, 0.2), MediaItem::Kind::Audio, next);
        b.bin({one, two, three}, true);
        QVERIFY(b.start(one));
        Ear ear(b.engine->mixer);
        QVERIFY(soon([&] { return b.track() == QStringLiteral("two"); }));
        pause(0.9);
        const auto s = ear.left();
        double low = 1, high = 0;
        for (size_t i = 9600; i + 4800 < s.size(); i += 4800) { const double l = loudness(s, i, 4800) / 0.1414; low = std::min(low, l); high = std::max(high, l); }
        // The curves themselves are measured in SoundTests. Here the second file is opened first, and a busy computer takes a tenth of a second for it.
        QVERIFY2(low > 0.85 && high < 1.1, qPrintable(QStringLiteral("as loud as before all the way: %1 to %2").arg(low).arg(high)));
        QVERIFY2(jump(s) < 0.03f, "no step");
        b.engine->playAfter({one.id});
        b.engine->step(1, OutputLayer::Audio);
        QVERIFY2(b.track() == QStringLiteral("one"), "a chosen track comes before the order of the list");
        QVERIFY(b.engine->upNext().isEmpty());
        b.context->commands()->run(Command::clear(OutputLayer::Audio));
        QVERIFY(!b.engine->sound());
    }
    void clearingFadesThenReleases()
    {
        Bench b;
        b.live.setMediaTransition({Transition::Kind::Dissolve, 0.4});
        const auto i = b.item(b.clip(QStringLiteral("loop.mp4"), 2));
        std::weak_ptr<MediaPlayback> p = b.start(i);
        const auto media = *b.live.media();
        b.context->commands()->run(Command::clear(OutputLayer::Media));
        QVERIFY(!b.engine->picture() && !p.expired());
        QQuickItem room;
        std::unique_ptr<QQuickItem> late(b.engine->makeItem(media, &room));
        pause(0.2);
        QVERIFY(!p.expired());
        QCOMPARE(int(p.lock()->phase()), int(Phase::Playing));
        QVERIFY(soon([&] { return p.expired(); }, 2));
    }
    void theTimeThatIsLeft()
    {
        Bench b;
        const auto clip = b.item(b.clip(QStringLiteral("clip.mp4"), 4), MediaItem::Kind::Video, [](MediaItem &i) { i.playback = PlaybackMode::Stop; }), loop = b.item(b.clip(QStringLiteral("loop.mp4"), 2));
        QSignalSpy told(&b.live, &LiveState::remainingChanged);
        QVERIFY(b.start(clip));
        QVERIFY(soon([&] { return b.live.videoRemaining() == std::optional(4.0); }));
        pause(1.2);
        QCOMPARE(b.live.videoRemaining(), std::optional(3.0));
        QVERIFY2(told.count() <= 3, "only whole seconds are told");
        b.start(loop);
        QVERIFY2(!b.live.videoRemaining(), "a looping background has no end");
        const auto tone = b.item(b.tone(QStringLiteral("t.wav"), 0.5), MediaItem::Kind::Audio, [](MediaItem &i) { i.playback = PlaybackMode::Stop; });
        QVERIFY(b.start(tone));
        QCOMPARE(b.live.audioRemaining(), std::optional(1.0));
        QVERIFY(soon([&] { return !b.live.audio() && !b.live.audioRemaining(); }));
    }
    void transportSeeksPausesAndSkips()
    {
        Bench b;
        const auto i = b.item(b.clip(QStringLiteral("clip.mp4"), 4), MediaItem::Kind::Video, [](MediaItem &x) { x.playback = PlaybackMode::Stop; x.inPoint = 0.5; x.outPoint = 3.5; });
        QVERIFY(b.start(i));
        using K = PlaybackAction::Kind;
        const auto at = [&] { return b.context->playback->playback(OutputLayer::Media)->position; };
        auto *c = b.context->playback;
        QVERIFY(c->perform({K::Pause, 0}, OutputLayer::Media));
        QVERIFY(!c->playback(OutputLayer::Media)->isPlaying);
        QVERIFY(c->perform({K::Seek, 2}, OutputLayer::Media));
        QVERIFY(std::abs(at() - 2) < 0.05);
        c->perform({K::Skip, 100}, OutputLayer::Media);
        QVERIFY2(std::abs(at() - 3.45) < 0.05, qPrintable(QString::number(at())));
        c->perform({K::Skip, -100}, OutputLayer::Media);
        QVERIFY(std::abs(at() - 0.5) < 0.05);
        b.engine->jumpToLast(1, OutputLayer::Media);
        QVERIFY(std::abs(at() - 2.5) < 0.05);
        QVERIFY(!c->perform({K::Seek, std::nan("")}, OutputLayer::Media));
        QVERIFY(!c->perform({K::Toggle, 0}, OutputLayer::Audio));
        c->perform({K::Toggle, 0}, OutputLayer::Media);
        QVERIFY(soon([&] { return b.engine->picture()->phase() == Phase::Ended; }));
    }
    void markersRunCommands()
    {
        Bench b;
        const auto i = b.item(b.tone(QStringLiteral("t.wav"), 2), MediaItem::Kind::Audio, [](MediaItem &x) { x.editSettings([](auto &s) { MediaMarker m; m.time = 0.4; m.name = QStringLiteral("Now"); m.command = Command::clear(OutputLayer::Audio); s.markers = {m}; }); });
        b.bin({i}, true);
        QVERIFY(b.start(i));
        QCOMPARE(b.engine->audio.nextMarkerName(), QStringLiteral("Now"));
        QVERIFY(soon([&] { return !b.live.audio(); }, 1.5));
    }
    void whatIsMissingKeepsWhatIsOnAir()
    {
        Bench b;
        const auto loop = b.item(b.clip(QStringLiteral("loop.mp4"), 2)), lost = b.item(b.file(QStringLiteral("lost.mp4")));
        b.bin({loop, lost});
        QVERIFY(b.start(loop));
        const auto s = b.live.media()->stamp;
        b.engine->play(lost);
        QCOMPARE(b.live.media()->stamp, s);
        QVERIFY(b.engine->notice() && b.engine->notice()->text.contains(QStringLiteral("lost")) && b.engine->notice()->button == QStringLiteral("Locate…"));
        const QString there = b.clip(QStringLiteral("elsewhere/lost.mp4"), 2);
        desktop::answer = [there](const desktop::Choice &) { return QStringList{there}; };
        b.engine->notice()->action();
        QCOMPARE(b.library.item(lost.id)->path, there);
        const auto bad = b.item(b.file(QStringLiteral("bad.mp4")));
        { QFile f(bad.path); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("no video"); }
        b.engine->dismiss();
        b.engine->play(bad);
        QVERIFY(soon([&] { return b.engine->notice().has_value(); }));
        QVERIFY(b.engine->notice()->text.contains(QStringLiteral("cannot be played")));
        QVERIFY(soon([&] { return !b.engine->video.problem().isEmpty(); }));
    }
    void foregroundTakesTurnsWithSlides()
    {
        Bench b;
        auto *song = slides(b, QStringLiteral("Song"), {std::nullopt, std::nullopt}, false);
        const auto big = picture(b, QStringLiteral("big.png"));
        auto *c = b.context->commands();
        c->show(song->content().cues[0].id(), song);
        QVERIFY(b.live.slide());
        b.engine->play(big);
        QVERIFY2(!b.live.slide() && b.live.media(), "the picture takes the words off");
        c->show(song->content().cues[1].id(), song);
        QVERIFY2(b.live.slide() && !b.live.media(), "and words take the picture off");
    }
    void inputsShowAndStop()
    {
        Bench b;
        const auto id = b.library.addInput(QStringLiteral("Test pattern"), InputSession::patternID);
        QCOMPARE(b.library.addInput(QStringLiteral("Again"), InputSession::patternID), id);
        b.context->commands()->run(Command::videoInput(id));
        QCOMPARE(b.live.videoInput(), std::optional(id));
        QVERIFY(soon([&] { const auto s = b.engine->session(id); return s && s->phase() == InputSession::Phase::Running && s->feed->frames() > 3; }));
        QVERIFY(b.engine->hold(id));
        b.context->commands()->run(Command::clear(OutputLayer::VideoInput));
        pause(0.6);
        QVERIFY2(b.engine->session(id), "a preview still holds it");
        b.engine->release(id);
        QVERIFY(soon([&] { return !b.engine->session(id); }));
        b.context->commands()->run(Command::videoInput(QUuid::createUuid()));
        QVERIFY(!b.live.videoInput() && b.engine->notice());
        const auto gone = b.library.addInput(QStringLiteral("Unplugged"), QStringLiteral("no-such-camera"));
        b.context->commands()->run(Command::videoInput(gone));
        QVERIFY2(soon([&] { return !b.live.videoInput(); }), "a camera that is not there does not stay on air");
        QVERIFY(b.engine->notice()->text.contains(QStringLiteral("not connected")));
    }
    void previewsAreSilent()
    {
        Bench b;
        Ear ear(b.engine->mixer);
        const auto p = b.engine->preview(b.item(b.clip(QStringLiteral("loud.mp4"), 1, QColor(230, 20, 20), true)));
        QVERIFY(soon([&] { return p->phase() == Phase::Paused && p->feed->hasPicture(); }));
        p->play();
        pause(0.5);
        QVERIFY(p->position() > 0.2);
        b.engine->endPreview(p);
        const auto heard = ear.left();
        QVERIFY(!heard.empty());
        QCOMPARE(begin(heard), heard.size());
    }
};
AMVON_TEST(LiveTests)
#include "LiveTests.moc"
