#include "Bench.h"
#include "MediaAudio/Engine/DJKeys.h"

using namespace amvon;
using namespace amvon::tests;
using Phase = MediaPlayback::Phase;

namespace {
/// A long background, and short entrances.
struct Desk {
    Bench b;
    QUuid background, entrance;
    DJ &dj = b.engine->dj;
    std::shared_ptr<MediaPlayback> sound() const { return b.engine->sound(); }
    QString playing() const { return b.track().value_or(QString()); }
    explicit Desk(int entrances = 3, double length = 0.7, const std::function<void(DJRules &, DJRules &)> &change = {})
    {
        DJRules back, one;
        one.ending = DJRules::Ending::Back;
        back.fade = back.crossfade = one.fade = 0.2;
        if (change) change(back, one);
        const auto tracks = [&](const QString &n, int count, double s) { QList<MediaItem> l; for (int k = 1; k <= count; ++k) l.append(b.item(tone(b, n + u' ' + QString::number(k), s), MediaItem::Kind::Audio)); return l; };
        background = b.library.addDJ(QStringLiteral("Background"), back, false, true, tracks(QStringLiteral("back"), 3, 30));
        entrance = b.library.addDJ(QStringLiteral("Entrance"), one, true, true, tracks(QStringLiteral("in"), entrances, length));
    }
    /// Made once and copied.
    static QString tone(Bench &b, const QString &name, double s)
    {
        static QTemporaryDir made;
        const QString one = made.filePath(QString::number(s) + QStringLiteral(".wav")), to = b.file(name + QStringLiteral(".wav"));
        if (!QFileInfo::exists(one)) make::tone(one, s, 440, 0.2);
        QDir().mkpath(QFileInfo(to).path());
        QFile::remove(to); QFile::copy(one, to);
        return to;
    }
    MediaItem hymn() { return b.item(tone(b, QStringLiteral("hymn"), 20), MediaItem::Kind::Audio, [](MediaItem &i) { i.playback = PlaybackMode::Stop; }); }
    bool runs(const QString &name) { return soon([&] { return playing().startsWith(name) && sound() && sound()->phase() == Phase::Playing; }); }
    void change(const QUuid &id, const std::function<void(MediaPlaylist &)> &f) { b.library.changePlaylist(id, f); }
    const MediaPlaylist &list(const QUuid &id) const { return *b.library.playlist(id); }
    struct Moment { double track, music, left; };
    /// Watches the end of an entrance: how loud it and the music before are, moment by moment.
    QList<Moment> ending()
    {
        const auto track = sound(), music = dj.held() ? dj.held()->playback : nullptr;
        QList<Moment> seen;
        soon([&] { if (track->phase() == Phase::Playing) seen.append({track->fadeLevel(), music && music->isPlaying() ? music->fadeLevel() : 0, track->remaining().value_or(0)}); return (sound() != track && track->fadeLevel() == 0) || !b.live.audio(); });
        return seen;
    }
};
}

/// The DJ panel with real players and a mixer that is not heard.
class DJTests : public QObject {
    Q_OBJECT
private slots:
    void entranceGivesTheMusicBackWhereItWas()
    {
        Desk d;
        QVERIFY(d.b.context->commands()->run(Command::playlist(d.background, Command::PlaylistCommand::Press)));
        QVERIFY(d.runs(QStringLiteral("back 1")));
        pause(0.8);
        const auto stamp = d.b.live.audio()->stamp;
        const auto player = d.sound();
        d.dj.press(d.entrance);
        QVERIFY(d.playing().startsWith(QStringLiteral("in ")));
        QCOMPARE(d.dj.current(), d.entrance);
        QVERIFY(d.dj.held() && d.dj.held()->playlist == d.background);
        QVERIFY(d.runs(QStringLiteral("in ")));
        QVERIFY2(soon([&] { return player->phase() == Phase::Paused; }), "it falls silent and waits");
        const double place = player->position();
        QVERIFY(place > 0.7 && place < 3);
        QVERIFY(soon([&] { return d.dj.current() == d.background; }));
        QCOMPARE(d.b.live.audio()->stamp, stamp);
        QCOMPARE(d.sound(), player);
        QVERIFY(d.runs(QStringLiteral("back 1")));
        QVERIFY2(player->position() >= place - 0.02 && player->position() < place + 0.6, qPrintable(QStringLiteral("from %1, now %2").arg(place).arg(player->position())));
        QVERIFY(!d.dj.held());
        QVERIFY(soon([&] { return player->fadeLevel() == 1; }));
        const double p = player->position();
        pause(0.3);
        QVERIFY(player->position() > p);
    }
    void theMusicComesBackAsSmoothlyAsItLeft()
    {
        Desk d(3, 2.5, [](DJRules &, DJRules &one) { one.fade = 0.8; one.crossfade = 0; });
        d.dj.press(d.background);
        QVERIFY(d.runs(QStringLiteral("back 1")));
        const auto music = d.sound();
        d.dj.press(d.entrance);
        QVERIFY(d.runs(QStringLiteral("in ")));
        QVERIFY(soon([&] { return d.dj.held() && d.dj.held()->playback->phase() == Phase::Paused; }));
        const auto seen = d.ending();
        int both = 0;
        for (const auto &m : seen) if (m.track > 0.05 && m.track < 0.95 && m.music > 0.05) { ++both; QVERIFY2(std::abs(m.track + m.music - 1) < 0.1, "one rises while the other falls"); }
        QVERIFY(both > 10);
        for (const auto &m : seen) if (m.left > 0.9) QVERIFY2(m.track == 1, "but not before the end");
        QVERIFY2(seen.last().track < 0.15, "nothing is cut off");
        QVERIFY(soon([&] { return music->fadeLevel() == 1; }));
        QVERIFY(d.sound() == music && music->phase() == Phase::Playing);
    }
    /// The same in the sound itself: the entrance is there at once while the music leaves, and at its end both together keep their loudness, without a hole and without a step.
    void theMixHasNoHoleAtEitherEnd()
    {
        Desk d(1, 3, [](DJRules &, DJRules &one) { one.fade = 0.8; });
        make::sound(d.b.file(QStringLiteral("in 1.wav")), 3, [](double t) { return 0.2 * std::sin(t * 660 * 2 * M_PI); });
        d.dj.press(d.background);
        QVERIFY(d.runs(QStringLiteral("back 1")));
        QVERIFY(soon([&] { return d.sound()->fadeLevel() == 1; }));
        Ear ear(d.b.engine->mixer);
        pause(0.4);
        d.dj.press(d.entrance);
        pause(1.2);
        const size_t alone = size_t(ear.frames());
        QVERIFY(soon([&] { return d.dj.current() == d.background; }));
        pause(1.4);
        const auto s = ear.left();
        // Two tones side by side at equal power are as loud as one: 0.2 / √2.
        const size_t piece = 4800;
        double low = 1, high = 0;
        for (size_t i = 0; i + piece < s.size(); i += piece) { const double l = loudness(s, i, piece) / 0.1414; low = std::min(low, l); if (i > alone) high = std::max(high, l); else QVERIFY2(l < 1.45, qPrintable(QString::number(l))); }
        QVERIFY2(low > 0.9 && high < 1.1, qPrintable(QStringLiteral("between %1 and %2").arg(low).arg(high)));
        // The steepest these tones get is 0.2 · 2π · 660 / 48000 = 0.0173 and 0.2 · 2π · 440 / 48000 = 0.0115. When the entrance comes both are there in full: 0.0288.
        QVERIFY2(jump(s) < 0.0295f, qPrintable(QString::number(double(jump(s)))));
    }
    void aShortTrackFadesInTheTimeItHas()
    {
        Desk d(3, 0.8, [](DJRules &, DJRules &one) { one.fade = 3; });
        d.dj.press(d.background);
        QVERIFY(d.runs(QStringLiteral("back 1")));
        const auto music = d.sound();
        d.dj.press(d.entrance);
        QVERIFY(d.runs(QStringLiteral("in ")));
        const auto seen = d.ending();
        QVERIFY2(std::any_of(seen.begin(), seen.end(), [](const auto &m) { return m.track == 1; }), "its first half is loud");
        QVERIFY2(seen.last().track < 0.3, "it is silent when its file is over");
        QVERIFY(d.sound() == music && music->isPlaying());
    }
    void withoutMusicToReturnTheTrackEndsAsRecorded()
    {
        Desk d(3, 1.2, [](DJRules &, DJRules &one) { one.fade = 0.5; });
        d.dj.press(d.entrance);
        QVERIFY(d.runs(QStringLiteral("in ")));
        for (const auto &m : d.ending()) if (m.left > 0.05) QVERIFY2(m.track == 1, "nothing played before");
        d.dj.press(d.background);
        QVERIFY(d.runs(QStringLiteral("back 1")));
        d.b.engine->perform({PlaybackAction::Kind::Pause, 0}, OutputLayer::Audio);
        d.dj.press(d.entrance);
        QVERIFY(d.runs(QStringLiteral("in ")));
        for (const auto &m : d.ending()) if (m.left > 0.05) QVERIFY2(m.track == 1, "paused music stays silent");
        QVERIFY(d.sound() && d.sound()->phase() == Phase::Paused);
        QCOMPARE(d.dj.current(), d.background);
    }
    void pressedAgainItEndsEarly()
    {
        Desk d(3, 20);
        d.dj.press(d.background);
        QVERIFY(d.runs(QStringLiteral("back 1")));
        d.dj.press(d.entrance);
        QVERIFY(d.runs(QStringLiteral("in ")));
        d.dj.press(d.entrance);
        QVERIFY2(d.dj.current() == d.background && d.playing() == QStringLiteral("back 1"), "the entrance key brings the music back");
        QVERIFY(d.runs(QStringLiteral("back")));
        d.dj.press(d.entrance);
        QVERIFY(d.runs(QStringLiteral("in ")));
        d.dj.press(d.background);
        QVERIFY2(d.dj.current() == d.background && !d.dj.held() && d.playing() == QStringLiteral("back 1"), "and so does its own key");
        QVERIFY(d.runs(QStringLiteral("back")));
        d.dj.press(d.background);
        QVERIFY2(!d.b.live.audio() && d.dj.current().isNull(), "background pressed again fades out");
    }
    void anotherEntranceKeepsTheMusicWaiting()
    {
        Desk d(3, 20, [](DJRules &, DJRules &one) { one.again = DJRules::Again::Another; });
        d.dj.press(d.background);
        QVERIFY(d.runs(QStringLiteral("back 1")));
        pause(0.3);
        const auto player = d.sound();
        d.dj.press(d.entrance);
        const QString first = d.playing();
        QVERIFY(d.runs(QStringLiteral("in ")));
        d.dj.press(d.entrance);
        QVERIFY2(d.playing() != first && d.playing().startsWith(QStringLiteral("in ")) && d.dj.held() && d.dj.held()->playback == player, "another track, the same music waits");
        d.b.engine->step(1, OutputLayer::Audio);
        QVERIFY2(d.dj.current() == d.entrance && d.dj.held() && d.dj.held()->playback == player, "the next track button too");
        d.dj.goBack();
        QVERIFY(d.sound() == player && d.dj.current() == d.background);
    }
    void anythingElseThatPlaysComesBackToo()
    {
        Desk d;
        const auto i = d.hymn();
        d.b.bin({i}, true);
        d.b.engine->play(i);
        QVERIFY(d.runs(QStringLiteral("hymn")));
        const auto player = d.sound();
        d.dj.press(d.entrance);
        QVERIFY(d.dj.held() && d.dj.held()->playlist.isNull());
        QVERIFY(soon([&] { return d.playing() == QStringLiteral("hymn"); }));
        QVERIFY(d.sound() == player && d.dj.current().isNull());
    }
    void silenceAndPausesStayAsTheyWere()
    {
        Desk d;
        d.dj.press(d.entrance);
        QVERIFY(!d.dj.held());
        QVERIFY(d.runs(QStringLiteral("in ")));
        QVERIFY2(soon([&] { return !d.b.live.audio(); }), "nothing played before, so nothing plays after");
        QVERIFY(d.dj.current().isNull());
        d.dj.press(d.background);
        QVERIFY(d.runs(QStringLiteral("back 1")));
        d.b.engine->perform({PlaybackAction::Kind::Pause, 0}, OutputLayer::Audio);
        QCOMPARE(d.sound()->phase(), Phase::Paused);
        d.dj.press(d.entrance);
        QVERIFY(soon([&] { return d.dj.current() == d.background; }));
        pause(0.2);
        QVERIFY2(d.sound()->phase() == Phase::Paused, "paused before, paused after");
        d.dj.press(d.background);
        QVERIFY2(d.runs(QStringLiteral("back 1")), "its key goes on after a pause");
    }
    void somethingElseTakesOver()
    {
        Desk d(3, 20);
        d.dj.press(d.background);
        QVERIFY(d.runs(QStringLiteral("back 1")));
        d.dj.press(d.entrance);
        QVERIFY(d.runs(QStringLiteral("in ")));
        d.b.context->commands()->run(Command::clear(OutputLayer::Audio));
        QVERIFY(!d.dj.held() && d.dj.current().isNull() && !d.b.live.audio());
        d.dj.press(d.background); d.dj.press(d.entrance);
        d.b.context->commands()->run(Command::audio(d.hymn()));
        QVERIFY(!d.dj.held() && d.dj.current().isNull() && d.playing() == QStringLiteral("hymn"));
        pause(0.6);
        QCOMPARE(d.playing(), QStringLiteral("hymn"));
    }
    void backgroundPlaysOnByItself()
    {
        Desk d(3, 0.7, [](DJRules &back, DJRules &) { back.crossfade = 0.3; });
        int n = 0;
        for (const auto &i : d.list(d.background).items) make::tone(i.path, 0.9 + 0.1 * n++, 440, 0.2);
        d.dj.press(d.background);
        QStringList seen;
        QVERIFY(soon([&] { const QString p = d.playing(); if (!p.isEmpty() && (seen.isEmpty() || seen.last() != p)) seen.append(p); return seen.size() == 4; }));
        QCOMPARE(seen, (QStringList{QStringLiteral("back 1"), QStringLiteral("back 2"), QStringLiteral("back 3"), QStringLiteral("back 1")}));
        d.change(d.background, [](MediaPlaylist &p) { p.repeats.reset(); });
        QVERIFY2(soon([&] { return !d.b.live.audio(); }), "without repeating it ends");
        QVERIFY(d.dj.current().isNull());
    }
    void randomIsFair()
    {
        Desk d(5);
        const auto list = d.list(d.entrance);
        QUuid last;
        QSet<QList<QUuid>> rounds;
        for (int n = 0; n < 6; ++n) {
            QList<QUuid> r;
            for (int k = 0; k < 5; ++k) { const auto t = d.b.library.pick(list, last, {}, true); QVERIFY(t); QVERIFY2(t->id != last, "never twice in a row"); d.b.library.markPlayed(t->id, list.id); last = t->id; r.append(t->id); }
            QCOMPARE(QSet<QUuid>(r.begin(), r.end()).size(), 5);
            rounds.insert(r);
        }
        QVERIFY2(rounds.size() > 1, "and in a different order");
    }
    void onlyTheStart()
    {
        Desk d(3, 20, [](DJRules &, DJRules &one) { one.longest = 0.8; one.fade = 0.3; });
        d.dj.press(d.background);
        QVERIFY(d.runs(QStringLiteral("back 1")));
        d.dj.press(d.entrance);
        QVERIFY(d.runs(QStringLiteral("in ")));
        const double t = hostNow();
        QVERIFY2(std::abs(d.b.engine->audio.endsAt() - 0.8) < 0.01, "the time left counts to the cut");
        QVERIFY(soon([&] { return d.dj.current() == d.background; }));
        QVERIFY2(hostNow() - t < 0.8, "the music before comes in while the cut track fades");
        QVERIFY(d.runs(QStringLiteral("back 1")));
    }
    void goesOnWhereItWasLeft()
    {
        Desk d(3, 20, [](DJRules &back, DJRules &) { back.resumes = true; });
        d.dj.start(d.background, d.list(d.background).items[1].id);
        QVERIFY(d.runs(QStringLiteral("back 2")));
        d.b.engine->perform({PlaybackAction::Kind::Seek, 12}, OutputLayer::Audio);
        QVERIFY(soon([&] { return d.sound() && d.sound()->position() > 12.1; }));
        d.dj.stop();
        pause(0.4);
        d.dj.press(d.background);
        QCOMPARE(d.playing(), QStringLiteral("back 2"));
        QVERIFY(d.runs(QStringLiteral("back 2")));
        QVERIFY(std::abs(d.sound()->position() - 12.2) < 0.4);
        d.change(d.background, [](MediaPlaylist &p) { p.dj->resumes = false; });
        d.dj.stop(); d.dj.press(d.background);
        QVERIFY2(d.playing() == QStringLiteral("back 1"), "otherwise from the top");
    }
    void badFilesLeaveNoSilence()
    {
        Desk d;
        const auto items = d.list(d.entrance).items;
        QFile::remove(items[0].path);
        { QFile f(items[1].path); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("no sound"); }
        d.b.engine->catalog.refresh(items);
        QVERIFY(soon([&] { return d.b.engine->catalog.isMissing(items[0]); }));
        d.dj.press(d.background);
        QVERIFY(d.runs(QStringLiteral("back 1")));
        for (int n = 0; n < 3; ++n) { d.dj.start(d.entrance); QVERIFY2(d.runs(QStringLiteral("in 3")), "the only good one"); }
        QVERIFY(soon([&] { return d.dj.current() == d.background; }));
        QFile::remove(items[2].path);
        d.change(d.entrance, [&](MediaPlaylist &p) { p.items = {items[1]}; });
        d.dj.start(d.entrance);
        QVERIFY(soon([&] { return d.dj.current() == d.background; }));
        QVERIFY2(d.runs(QStringLiteral("back 1")), "with nothing good, the music before goes on");
        d.change(d.entrance, [](MediaPlaylist &p) { p.items.clear(); });
        d.b.engine->dismiss();
        d.dj.press(d.entrance);
        QVERIFY2(d.playing() == QStringLiteral("back 1") && d.b.engine->notice(), "an empty playlist only says so");
    }
    void musicThatEndsWhileItFadesGoesOnWithTheNext()
    {
        Desk d(3, 0.7, [](DJRules &back, DJRules &one) { one.fade = 0.8; back.crossfade = 0; });
        d.dj.press(d.background);
        QVERIFY(d.runs(QStringLiteral("back 1")));
        d.b.engine->perform({PlaybackAction::Kind::Seek, 29.6}, OutputLayer::Audio);
        QVERIFY(soon([&] { return d.sound() && d.sound()->position() > 29.65 && d.sound()->phase() == Phase::Playing; }));
        d.dj.press(d.entrance);
        QVERIFY(soon([&] { return d.dj.held() && d.dj.held()->playback->phase() == Phase::Ended; }));
        QVERIFY(soon([&] { return d.playing() == QStringLiteral("back 2"); }));
        QCOMPARE(d.dj.current(), d.background);
    }
    void rulesAreHeardAtOnce()
    {
        Desk d(3, 0.7, [](DJRules &back, DJRules &) { back.volume = 0.5; });
        d.dj.press(d.background);
        QVERIFY(d.runs(QStringLiteral("back 1")));
        QCOMPARE(d.sound()->level(), 0.5);
        d.change(d.background, [](MediaPlaylist &p) { p.dj->volume = 0.25; p.dj->longest = 10; });
        QCOMPARE(d.sound()->level(), 0.25);
        QCOMPARE(d.sound()->outPoint(), 10.0);
        d.b.library.removePlaylist(d.background);
        QVERIFY2(d.playing() == QStringLiteral("back 1"), "deleting the list does not cut the music");
    }
    void tracksKeepTheirRulesFromMacros()
    {
        Desk d(3, 20);
        const auto track = d.list(d.entrance).items[1];
        auto *c = d.b.context->commands();
        d.dj.press(d.background);
        QVERIFY(d.runs(QStringLiteral("back 1")));
        c->run(Command::audio(track));
        QVERIFY(d.playing() == QStringLiteral("in 2") && d.dj.current() == d.entrance && d.dj.held());
        auto i = track;
        i.id = QUuid::createUuid();
        c->run(Command::audio(i));
        QVERIFY2(d.dj.current().isNull() && d.playing() == QStringLiteral("in 2"), "a slide with the same file is not the playlist");
        QVERIFY(c->run(Command::playlist(d.background, Command::PlaylistCommand::Play)));
        QVERIFY(c->run(Command::playlist(d.background, Command::PlaylistCommand::Play)));
        QVERIFY2(d.dj.current() == d.background, "play never stops");
        QVERIFY(!c->run(Command::playlist(QUuid::createUuid(), Command::PlaylistCommand::Press)));
        QVERIFY2(d.b.library.playlists(true).isEmpty() && d.b.library.djPlaylists().size() == 2, "the audio bin does not list them");
    }
    void shortcuts()
    {
        Desk d(3, 20);
        DJKeys keys(d.b.engine.get());
        const KeyShortcut one(18, KeyShortcut::Control), two(19, KeyShortcut::Control);
        QVERIFY(keys.free() == std::optional(one));
        d.change(d.background, [&](MediaPlaylist &p) { p.dj->shortcut = one; });
        QVERIFY(keys.free() == std::optional(two));
        d.b.context->ui()->addMenu(QStringLiteral("View"), QStringLiteral("Something"), two, [] {});
        QVERIFY(keys.free() == std::optional(KeyShortcut(20, KeyShortcut::Control)));
        d.change(d.entrance, [&](MediaPlaylist &p) { p.dj->shortcut = KeyShortcut("F7"); });
        QVERIFY(keys.trigger(one));
        QCOMPARE(d.playing(), QStringLiteral("back 1"));
        QVERIFY(keys.trigger(one, true));
        QVERIFY2(d.playing() == QStringLiteral("back 1"), "holding a key counts once");
        QVERIFY(d.runs(QStringLiteral("back 1")));
        QVERIFY(keys.trigger("F7"));
        QCOMPARE(d.dj.current(), d.entrance);
        QVERIFY(!keys.trigger("F6"));
        QVERIFY(keys.trigger(*keys.shortcut(DJKeys::Action::Stop)));
        QVERIFY(!d.b.live.audio() && !d.dj.held());
        QCOMPARE(keys.user(one), QStringLiteral("Background"));
        QCOMPARE(keys.user(one, text(d.background)), QString());
        QCOMPARE(keys.user(two), QStringLiteral("Something"));
        QStringList titles;
        for (const auto &m : d.b.context->ui()->menuItems()) if (m.menu == QStringLiteral("DJ")) titles.append(m.title);
        QCOMPARE(titles, (QStringList{QStringLiteral("Background"), QStringLiteral("Entrance"), QStringLiteral("Next track"), QStringLiteral("Fade out")}));
    }
};
AMVON_TEST(DJTests)
#include "DJTests.moc"
