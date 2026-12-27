#include "Bench.h"
#include "MediaAudio/Interface/Parts.h"
#include <QDir>
#include <QJsonDocument>
#include <QPainter>

using namespace amvon;
using namespace amvon::tests;
using Kind = MediaItem::Kind;

/// Bins, links to files, settings, and what is read about files.
class LibraryTests : public QObject {
    Q_OBJECT
    static void put(const QString &path, const QByteArray &d) { QDir().mkpath(QFileInfo(path).path()); QFile f(path); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(d); }
    static QList<MediaItem> items(Bench &b, int n, Kind k = Kind::Audio) { QList<MediaItem> l; for (int i = 0; i < n; ++i) { const auto p = b.file(QStringLiteral("%1.wav").arg(i)); put(p, QByteArray(1, char(i))); l.append(b.item(p, k)); } return l; }
    static QString order(const QList<MediaItem> &l) { QString r; for (const auto &i : l) r += i.name; return r; }
    static MediaLibrary::ImportResult add(Bench &b, const QStringList &paths, const QUuid &to = {})
    {
        std::optional<MediaLibrary::ImportResult> r;
        b.library.add(paths, to, {}, [&](const auto &x) { r = x; });
        soon([&] { return r.has_value(); });
        return r.value_or(MediaLibrary::ImportResult{});
    }
    /// A folder that does not count as passing: files in the temporary folder of the system are copied, because they go away.
    static QString lasting(const QTemporaryDir &d) { return files::standard(QFileInfo(d.path()).absoluteFilePath()); }
private slots:
    void everyEndIsReadBackAsChosen()
    {
        for (const auto kind : {MediaItem::Kind::Video, MediaItem::Kind::Audio, MediaItem::Kind::Image}) {
            const auto all = mediaEndChoices(kind);
            QSet<QString> names;
            MediaItem plain; plain.kind = kind;
            for (const auto e : all) names.insert(title(e, plain));
            QCOMPARE(names.size(), all.size());
            for (const auto a : all) for (const auto e : all) { MediaItem i; i.kind = kind; apply(a, i); apply(e, i); QVERIFY(mediaEnd(i) == e); }
        }
        QVERIFY(mediaEndChoices(MediaItem::Kind::Input).isEmpty());
        MediaItem i; i.kind = MediaItem::Kind::Video;
        auto s = i.settings(); s.loopCount = 3; i.setSettings(s);
        apply(MediaEnd::Loop, i); QVERIFY(i.playback == PlaybackMode::Loop && !i.settings().loopCount);
        apply(MediaEnd::Clear, i); QVERIFY(i.playback == PlaybackMode::Stop && i.settings().clearsAtEnd);
        apply(MediaEnd::Hold, i); QVERIFY(i.playback == PlaybackMode::Stop && !i.settings().clearsAtEnd);
        apply(MediaEnd::Next, i); QVERIFY(i.playback == PlaybackMode::Next);
    }
    // MARK: Values
    void timesAddUp()
    {
        const auto whole = [](const QString &t) { int r = 0; for (const auto &p : t.split(u':')) r = r * 60 + p.toInt(); return r; };
        for (double at = 0; at <= 20; at += 0.13) QCOMPARE(whole(times::passed(at)) + whole(times::left(20 - at)), 20);
        // A length that is not whole can come out one second short, never longer than the length shown.
        for (double at = 0; at <= 6.9; at += 0.13) { const int n = whole(times::passed(at)) + whole(times::left(6.9 - at)); QVERIFY(n == 6 || n == 7); }
        MediaItem i("a", "/a.mov", Kind::Video);
        QCOMPARE(mediaui::playingTime(i, 8), 8.0);
        i.inPoint = 0.5; i.outPoint = 7.4;
        QVERIFY(std::abs(mediaui::playingTime(i, 8) - 6.9) < 1e-9);
        i.outPoint = 20;
        QCOMPARE(mediaui::playingTime(i, 8), 7.5);
    }
    void timesCanBeTyped()
    {
        QCOMPARE(times::read("1:02.5"), std::optional(62.5)); QCOMPARE(times::read("90"), std::optional(90.0)); QCOMPARE(times::read("1:00:01"), std::optional(3601.0)); QCOMPARE(times::read("0,5"), std::optional(0.5));
        QVERIFY(!times::read("abc") && !times::read("-3") && !times::read(""));
        QCOMPARE(times::exact(62.5), "1:02.50");
    }
    void optionsSurviveAndDefaultsStoreNothing()
    {
        MediaItem i("a", "/a.mov", Kind::Video);
        MediaMarker m;
        m.time = 3; m.name = "Turn"; m.command = Command::clearAll();
        i.editSettings([&](auto &s) { s.effects.sepia = 0.4; s.softLoop = 1.5; s.markers = {m}; });
        MediaItem back;
        QVERIFY(json::read(QJsonValue(QJsonDocument::fromJson(QJsonDocument(json::write(i).toObject()).toJson()).object()), back));
        QVERIFY(back == i);
        QCOMPARE(back.settings().markers.size(), 1);
        i.editSettings([](auto &s) { s = MediaOptions(); });
        QVERIFY(!json::write(i).toObject().contains("options"));
    }
    /// The settings are written exactly as the Mac app writes them.
    void settingsAreThoseOfTheMac()
    {
        QFile f(data("golden/media-settings.json"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const auto one = QJsonDocument::fromJson(f.readAll()).array()[0].toObject();
        MediaSettings s;
        QVERIFY(json::read(QJsonValue(one), s));
        QVERIFY(s.hidesLists && s.webSearch == WebSearch::YouTube && s.recording.codec == RecordingSettings::Codec::H264);
        QCOMPARE(json::write(s).toObject(), one);
        MediaSettings part;
        QVERIFY(json::read(QJsonValue(QJsonDocument::fromJson(R"({"masterVolume":0.4,"recording":{"codec":"hevc"}})").object()), part));
        QVERIFY(part.masterVolume == 0.4 && part.crossfade == 2 && part.recording.codec == RecordingSettings::Codec::Hevc && part.recording.frameRate == 30);
    }
    void recordingSizeFollowsTheScreen()
    {
        RecordingSettings s;
        QCOMPARE(s.size(ProSize(1920, 1080)), QSize(1920, 1080));
        s.height = 720;
        QCOMPARE(s.size(ProSize(3840, 1080)), QSize(2560, 720));
        QCOMPARE(s.size(ProSize(1023, 767)).width() % 2, 0); // encoders need even sizes
    }

    // MARK: The bins
    void movingKeepsOrder()
    {
        Bench b;
        const auto a = items(b, 5, Kind::Video);
        const auto p = b.bin(a);
        const auto now = [&] { return order(b.library.playlist(p)->items); };
        b.library.move({a[3].id, a[4].id}, p, a[1].id); QCOMPARE(now(), "03412");
        b.library.move({a[0].id}, p); QCOMPARE(now(), "34120");
        b.library.move({a[3].id, a[4].id}, p, a[4].id); QCOMPARE(now(), "34120"); // dropping on itself changes nothing
        const auto q = b.library.addPlaylist("Second", false);
        b.library.move({a[1].id}, q);
        QCOMPARE(b.library.playlistOf(a[1].id)->id, q); QCOMPARE(now(), "3420");
        const auto sounds = b.library.addPlaylist("Sounds", true);
        b.library.move({a[2].id}, sounds); QCOMPARE(now(), "3420"); // videos stay out of audio playlists
    }
    void nextFollowsOrderRepeatAndMissing()
    {
        Bench b;
        auto a = items(b, 4);
        a[1].path = "/nowhere/x.wav";
        const auto p = b.bin(a, true);
        b.engine->catalog.refresh(a);
        QVERIFY(soon([&] { return b.engine->catalog.isMissing(a[1]); }));
        const auto next = [&](int n, int step = 1) { const auto x = b.library.next(a[n].id, step); return x ? x->name : QString("-"); };
        QCOMPARE(next(0), "2"); // a missing track is passed over
        QCOMPARE(next(3), "-");
        b.library.changePlaylist(p, [](MediaPlaylist &l) { l.repeats = true; });
        QCOMPARE(next(3), "0"); QCOMPARE(next(0, -1), "3");
    }
    void shufflePlaysEverythingOnce()
    {
        Bench b;
        const auto a = items(b, 8);
        const auto p = b.bin(a, true);
        b.library.changePlaylist(p, [](MediaPlaylist &l) { l.shuffles = true; });
        QList<QUuid> seen{a[0].id};
        while (const auto n = b.library.next(seen.last())) { seen.append(n->id); if (seen.size() > 20) break; }
        QCOMPARE(seen.size(), 8);
        QCOMPARE(QSet<QUuid>(seen.begin(), seen.end()).size(), 8);
        b.library.changePlaylist(p, [](MediaPlaylist &l) { l.repeats = true; });
        QUuid now = seen.last();
        for (int i = 0; i < 20; ++i) { const auto n = b.library.next(now); QVERIFY(n && n->id != now); now = n->id; }
    }
    void slidesUseTheBinsSettings()
    {
        Bench b;
        auto i = items(b, 1, Kind::Video)[0];
        i.editSettings([](auto &s) { s.effects.sepia = 1; }); i.playback = PlaybackMode::Next;
        b.bin({i});
        QVERIFY(b.library.resolved(MediaItem("x", i.path, Kind::Video)) == i);
        auto old = i;
        old.editSettings([](auto &s) { s = MediaOptions(); }); old.isForeground = true;
        const auto r = b.library.resolved(old);
        QVERIFY(r.settings().effects.sepia == 1 && r.isForeground);
        QVERIFY2(b.library.resolved(MediaItem("ding", "/x/ding.wav", Kind::Audio)).playback == PlaybackMode::Stop, "a sound that belongs to a slide plays once");
    }
    void addedFilesStayWhereTheyAre()
    {
        Bench b;
        const QTemporaryDir place(QCoreApplication::applicationDirPath() + QStringLiteral("/links-XXXXXX"));
        const QString file = lasting(place) + QStringLiteral("/песня №1.png");
        make::picture(file, Qt::red);
        QVERIFY2(!b.workspace->copiesMedia(), "links are the rule until the user asks for copies");
        const auto r = add(b, {file});
        QCOMPARE(r.added.size(), 1);
        QCOMPARE(b.library.item(r.added[0])->path, file);
        QVERIFY(QDir(b.workspace->mediaPath()).isEmpty());
    }
    void missingFilesAreCountedWithoutBeingSeen()
    {
        Bench b;
        make::picture(b.file("here.png"), Qt::red);
        QList<MediaItem> l{b.item(b.file("here.png"), Kind::Image)};
        for (int i = 0; i < 40; ++i) l.append(b.item(b.file(QStringLiteral("gone %1.mp4").arg(i))));
        b.bin(l);
        QVERIFY(soon([&] { return std::count_if(l.begin(), l.end(), [&](const auto &i) { return b.engine->catalog.isMissing(i); }) == 40; }));
    }
    void importSortsCopiesAndSkips()
    {
        Bench b;
        b.workspace->setCopiesMedia(true);
        const QString from = b.file("from");
        QDir().mkpath(from + "/sub");
        make::picture(from + "/a.png", Qt::red); make::picture(from + "/sub/a.png", Qt::blue); make::tone(from + "/t.wav", 0.2);
        put(from + "/notes.txt", "hello");
        const auto bin = b.library.addPlaylist("Backs", false);
        const auto r = add(b, {from, from + "/notes.txt"}, bin);
        QVERIFY(r.added.size() == 3 && r.skipped == QStringList("notes.txt") && r.elsewhere == 1);
        const QString store = b.workspace->mediaPath();
        QStringList stored;
        for (const auto &i : b.library.playlist(bin)->items) { stored.append(QFileInfo(i.path).fileName()); QVERIFY(i.path.startsWith(store)); }
        QCOMPARE(stored, QStringList({"a.png", "a 2.png"})); // same name, different picture
        const auto sounds = b.library.playlists(true);
        QVERIFY(sounds.size() == 1 && order(sounds[0].items) == "t" && sounds[0].items[0].playback == PlaybackMode::Next);
        add(b, {from + "/a.png"}, bin);
        QCOMPARE(QDir(store).entryList(QDir::Files).size(), 3); // the same file is not copied twice
    }
    void relinkFindsMissingFiles()
    {
        Bench b;
        const QString place = b.file("moved/deep");
        QDir().mkpath(place);
        make::picture(place + "/Sea.PNG", Qt::blue); make::picture(place + "/sky.jpg", Qt::blue); make::tone(place + "/song.wav", 0.1);
        const auto old = [&](const char *n, Kind k = Kind::Image) { return b.item(QStringLiteral("/old/") + QLatin1String(n), k); };
        const QList<MediaItem> a{old("sea.png"), old("sky.png"), old("song.mov", Kind::Video), old("gone.png"), old("sea.png")};
        b.bin(a);
        QVERIFY(soon([&] { return b.library.missing().size() == 5; }));
        int found = -1;
        b.library.relinkMissing(b.file("moved"), [&](int n) { found = n; });
        QVERIFY(soon([&] { return found >= 0; }));
        QCOMPARE(found, 3);
        const auto names = [&] { QStringList l; for (const auto &i : b.library.missing()) l.append(i.name); return l; };
        QVERIFY(soon([&] { return names() == QStringList({"song", "gone"}); })); // a sound never replaces a video
        QCOMPARE(b.library.item(a[0].id)->path, b.library.item(a[4].id)->path);
        b.library.relink(a[3].id, place + "/sky.jpg");
        QVERIFY(soon([&] { return names() == QStringList("song"); }));
    }

    // MARK: What is read about files
    void detailsAndThumbnails()
    {
        Bench b;
        auto &c = b.engine->catalog;
        const QString clip = b.clip("clip.mp4", 1, Qt::red), bad = b.file("bad.mov");
        put(bad, QByteArray(5000, 7));
        make::picture(b.file("p.png"), Qt::green);
        const auto details = [&](const MediaItem &i) { c.want(i); soon([&] { return c.info(i) != nullptr; }); const auto *x = c.info(i); return x ? *x : MediaCatalog::Info{}; };
        const auto i = details(b.item(clip));
        QVERIFY(i.problem == MediaCatalog::Problem::None && std::abs(i.duration.value_or(0) - 1) < 0.05); QCOMPARE(i.size, QSizeF(320, 180));
        QVERIFY(details(b.item(bad)).problem == MediaCatalog::Problem::Damaged);
        QVERIFY(details(b.item(b.file("no.mov"))).problem == MediaCatalog::Problem::Missing);
        QCOMPARE(details(b.item(b.file("p.png"), Kind::Image)).size, QSizeF(64, 36));
        const auto small = [&](const MediaItem &x) { QImage r; bool done = false; r = c.thumbnail(x, &b.engine->catalog, [&](const QImage &p) { r = p; done = true; }); if (r.isNull()) soon([&] { return done; }); return r; };
        const auto film = small(b.item(clip)), still = small(b.item(b.file("p.png"), Kind::Image));
        QVERIFY(!film.isNull() && film.pixelColor(film.width() / 2, film.height() / 2).red() > 200 && film.pixelColor(film.width() / 2, film.height() / 2).green() < 50);
        QVERIFY(!still.isNull() && still.pixelColor(still.width() / 2, still.height() / 2).green() > 200);
        QVERIFY(small(b.item(bad)).isNull());
        // For slides that show a video.
        const auto frame = MediaCatalog::videoFrame(clip);
        QVERIFY(!frame.isNull() && frame.pixelColor(frame.width() / 2, frame.height() / 2).red() > 200);
    }
    void aFileThatMayNotBeReadIsNamedAsSuch()
    {
#ifdef Q_OS_WIN
        QSKIP("rights work differently there");
#else
        Bench b;
        const QString file = b.file("a.png");
        make::picture(file, Qt::red);
        QFile::setPermissions(file, {});
        const auto i = b.item(file, Kind::Image);
        b.engine->catalog.want(i);
        QVERIFY(soon([&] { return b.engine->catalog.info(i) != nullptr; }));
        QVERIFY(b.engine->catalog.info(i)->problem == MediaCatalog::Problem::NoAccess);
        QFile::setPermissions(file, QFile::ReadOwner | QFile::WriteOwner);
#endif
    }
};
AMVON_TEST(LibraryTests)
#include "LibraryTests.moc"
