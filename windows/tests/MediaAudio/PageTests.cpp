#include "Pages.h"

using namespace amvon;
using namespace amvon::tests;
using Kind = MediaItem::Kind;

/// The pages as a person uses them: with the mouse and the keyboard.
class PageTests : public QObject {
    Q_OBJECT
    std::unique_ptr<Pages> p;
    QString picture(const QString &name, const QColor &c) { const QString f = p->b.file(name + QStringLiteral(".png")); make::picture(f, c, {320, 180}); return f; }
    MediaItem still(const QString &name, const QColor &c = Qt::darkCyan) { return p->b.item(picture(name, c), Kind::Image); }
    QString onAir() const { return p->b.now().value_or(QString()); }
    QString heard() const { return p->b.track().value_or(QString()); }
    QList<MediaItem> items(const QUuid &list) const { return p->b.library.playlist(list)->items; }
    static QString names(const QList<MediaItem> &l) { QStringList r; for (const auto &i : l) r.append(i.name); return r.join(u','); }
    static MediaMarker chorus() { MediaMarker m; m.time = 1; m.name = QStringLiteral("Chorus"); return m; }
private slots:
    void init() { p = std::make_unique<Pages>(); }
    void cleanup() { const auto l = p->warnings; p.reset(); QCOMPARE(l.join(u'\n'), QString()); }

    void aClickPlaysAndMoreAreChosen()
    {
        const auto list = p->b.bin({still("One"), still("Two", Qt::darkRed), still("Three", Qt::darkGreen)});
        p->open("MediaBin", {1000, 240});
        QVERIFY(soon([&] { return p->has("One"); }));
        p->shot("bin");
        p->click("Two");
        QCOMPARE(onAir(), "Two");
        p->click("One", Qt::LeftButton, Qt::ControlModifier);
        QCOMPARE(onAir(), "Two");
        QCOMPARE(p->desk->bin.targets(items(list)[0].id).size(), 2);
        // The keyboard goes on from there.
        p->key(Qt::Key_Right);
        p->key(Qt::Key_Right);
        p->key(Qt::Key_Return);
        QCOMPARE(onAir(), "Three");
        p->key(Qt::Key_Delete);
        QCOMPARE(names(items(list)), "One,Two");
        QVERIFY(p->desk->engine->notice() && p->desk->engine->notice()->button == u"Undo");
        p->shot("removed");
        p->click("Show as list");
        p->settle(20);
        p->shot("bin-list");
        p->doubleClick("One");
        QCOMPARE(onAir(), "One");
    }
    void theMenuOfAnItem()
    {
        auto i = p->b.item(p->b.clip("Film.mp4", 0.6)); i.scaling = MediaScaling::Fill; i.playback = PlaybackMode::Loop;
        const auto list = p->b.bin({i});
        p->open("MediaBin", {1000, 560});
        QVERIFY(soon([&] { return p->has("Film"); }));
        const auto open = [&] { p->click("Film", Qt::RightButton); p->fade(); };
        open();
        for (const char *t : {"Scale to fill", "Scale to fit", "Stretch to fill", "Loop endlessly", "Play once and hold", "Play once and clear"}) QVERIFY2(p->has(t), t);
        const auto isOn = [&](const char *t) { auto *x = p->find(t); return x && x->property("checked").toBool(); };
        QVERIFY(isOn("Scale to fill") && isOn("Loop endlessly") && !isOn("Stretch to fill"));
        p->shot("item-menu");
        p->click("Stretch to fill");
        p->fade();
        open();
        QVERIFY(isOn("Stretch to fill"));
        p->click("Play once and clear");
        const auto now = items(list)[0];
        QVERIFY(now.scaling == MediaScaling::Stretch && mediaEnd(now) == MediaEnd::Clear);
    }
    void filesAreDropped()
    {
        const auto list = p->b.bin({still("One")});
        const QString more = picture("Dropped", Qt::darkBlue), track = p->b.tone("song.wav", 0.5);
        p->open("MediaBin", {1000, 240});
        QMimeData d;
        d.setUrls({QUrl::fromLocalFile(more)});
        QVERIFY(p->drop(&d, {700, 150}));
        QVERIFY(soon([&] { return items(list).size() == 2; }));
        QCOMPARE(items(list)[1].name, "Dropped");
        p->open("AudioBin", {330, 400});
        QMimeData s;
        s.setUrls({QUrl::fromLocalFile(track)});
        QVERIFY(p->drop(&s, {160, 200}));
        QVERIFY(soon([&] { return p->b.library.playlists(true).size() == 1 && p->b.library.playlists(true)[0].items.size() == 1; }));
    }
    void transportShowsWhatPlays()
    {
        p->open("TransportPanel", {340, 400});
        QVERIFY(p->says(QStringLiteral("Nothing is playing")));
        p->shot("quiet");
        QVERIFY(p->b.start(p->b.item(p->b.clip("Waves.mp4", 3), Kind::Video, [](MediaItem &i) { i.editSettings([](auto &s) { s.markers = {chorus()}; }); })));
        QVERIFY(p->b.start(p->b.item(p->b.tone("Evening song.wav", 6), Kind::Audio, [](MediaItem &i) { i.playback = PlaybackMode::Next; })));
        p->settle(40);
        QVERIFY(p->says(QStringLiteral("Waves")) && p->says(QStringLiteral("Evening song")));
        p->shot("transport");
        p->click("Clear audio");
        QVERIFY(!p->b.track());
        QCOMPARE(onAir(), "Waves");
        p->click("Pause");
        QVERIFY(soon([&] { return p->b.engine->picture()->phase() == MediaPlayback::Phase::Paused; }));
    }
    void theSmallWindowStartsPlaylists()
    {
        p->open("NowPlaying", {344, 300});
        QVERIFY(p->says(QStringLiteral("Nothing is playing")) && !p->has("Start a playlist"));
        const auto evening = p->b.bin({p->b.item(p->b.tone("Evening song.wav", 6), Kind::Audio)}, true);
        const auto breaks = p->b.library.addDJ(QStringLiteral("Break"), {}, false, true, {p->b.item(p->b.tone("Coffee.wav", 6), Kind::Audio)});
        p->settle(20);
        QVERIFY(p->has("Start a playlist"));
        const auto start = [&](const QUuid &id) {
            const auto name = p->b.library.playlist(id)->name;
            for (const auto &r : p->desk->rows(QStringLiteral("start"))) if (r.toMap()["title"] == name) { p->desk->run(r.toMap()["id"].toInt()); return true; }
            return false;
        };
        QVERIFY(start(breaks));
        QVERIFY(soon([&] { return p->b.track() == QStringLiteral("Coffee"); }));
        QVERIFY(p->desk->rows(QStringLiteral("start"))[0].toMap()["checked"].toBool());
        QVERIFY(start(evening));
        QVERIFY(soon([&] { return p->b.track() == QStringLiteral("Evening song"); }));
        p->settle(20);
        QVERIFY(soon([&] { return p->says(QStringLiteral("Evening song")) && p->has("Pause"); })); // it begins when enough of it is read
        QVERIFY(!p->has("Edit “Evening song”"));
        p->shot("now-playing");
    }
    void inspectorKnowsEveryKind()
    {
        auto lost = p->b.item(p->b.file("gone.mp4"));
        MediaItem camera; camera.name = "Camera"; camera.kind = Kind::Input; camera.path = "input:none";
        const auto list = p->b.bin({lost, camera, still("Photo")});
        const auto songs = p->b.bin({p->b.item(p->b.tone("song.wav", 2), Kind::Audio)}, true);
        p->open("MediaInspector", {1000, 640});
        const auto show = [&](const MediaItem &i, const char *name) { p->b.engine->inspect(i.id); p->settle(300); p->shot(name); };
        show(items(list)[0], "inspector-missing");
        QVERIFY(p->has("Flip left and right"));
        show(items(list)[1], "inspector-input");
        QVERIFY(!p->has("Start here"));
        show(items(list)[2], "inspector-still");
        QVERIFY(!p->has("Start here") && p->has("Flip left and right"));
        show(items(songs)[0], "inspector-sound");
        QVERIFY(p->has("Start here") && !p->has("Flip left and right"));
    }
    void inspectorChangesAnItem()
    {
        const auto list = p->b.bin({p->b.item(p->b.clip("Waves.mp4", 3))});
        p->b.engine->inspect(items(list)[0].id);
        p->open("MediaInspector", {940, 660});
        QVERIFY(soon([&] { return p->desk->inspector.length() > 2.5; }));
        QTest::qWait(300);
        p->shot("inspector");
        p->click("Flip left and right");
        QVERIFY(items(list)[0].settings().flipHorizontal);
        p->desk->inspector.seek(1);
        p->click("Start here");
        QCOMPARE(items(list)[0].inPoint, 1.0);
        p->click(QStringLiteral("Add a marker at ") + mediaui::MediaDesk::exact(1));
        QCOMPARE(items(list)[0].settings().markers.size(), 1);
        p->settle(20);
        p->shot("inspector-marker");
    }
    void djHasPadsAndRules()
    {
        auto &dj = p->desk->dj;
        p->open("DJPanel", {380, 620});
        QVERIFY(p->says(QStringLiteral("No playlists yet")));
        p->shot("dj-empty");
        p->click("New playlist");
        p->fade();
        p->shot("dj-new");
        p->type("Lobby");
        p->key(Qt::Key_Return);
        QCOMPARE(p->b.library.djPlaylists().size(), 1);
        QCOMPARE(p->b.library.djPlaylists()[0].name, "Lobby");
        QCOMPARE(dj.open(), amvon::text(p->b.library.djPlaylists()[0].id));
        p->fade();
        p->shot("dj-tracks-empty");
        const auto id = p->b.library.djPlaylists()[0].id;
        p->b.library.changePlaylist(id, [&](MediaPlaylist &l) { l.items = {p->b.item(p->b.tone("a.wav", 4), Kind::Audio), p->b.item(p->b.tone("b.wav", 4), Kind::Audio)}; });
        p->settle(100);
        p->shot("dj-tracks");
        p->click("Rules for the whole playlist");
        p->settle(20);
        p->shot("dj-rules");
        QVERIFY(p->b.library.playlist(id)->shuffles == true);
        p->click("In random order");
        QVERIFY(p->b.library.playlist(id)->shuffles != true);
        p->click("All playlists");
        p->click("Lobby");
        QVERIFY(soon([&] { return p->b.engine->sound() && p->b.engine->sound()->phase() == MediaPlayback::Phase::Playing; }));
        p->settle(300);
        p->shot("dj-pads");
        p->click("All shortcuts");
        p->fade();
        p->shot("dj-shortcuts");
    }
    void settingsPages()
    {
        for (const auto *n : {"AudioSettings", "MediaSettings", "RecordingSettings"}) { p->open(QString::fromLatin1(n), {660, 520}); p->settle(60); p->shot(QString::fromLatin1(n)); }
        p->open("MediaSettings", {660, 520});
        p->click("Copy added files into the workspace");
        QVERIFY(p->b.workspace->copiesMedia());
    }
};
AMVON_TEST(PageTests)
#include "PageTests.moc"
