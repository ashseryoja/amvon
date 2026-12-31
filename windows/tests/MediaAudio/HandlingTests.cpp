#include "Pages.h"
#include "MediaAudio/Module.h"
#include <QSettings>

using namespace amvon;
using namespace amvon::tests;
using Kind = MediaItem::Kind;

namespace {
/// Stands for the slides: takes every key unless the item with the keyboard wants it.
class Slides : public QObject {
public:
    explicit Slides(QQuickWindow *w) : window(w) { w->installEventFilter(this); }
    QList<int> keys;
    bool eventFilter(QObject *, QEvent *e) override
    {
        if (e->type() != QEvent::KeyPress) return false;
        const auto *i = window->activeFocusItem();
        if (i && i->property("takesKeys").toBool()) return false;
        keys.append(static_cast<QKeyEvent *>(e)->key());
        return true;
    }
private:
    QQuickWindow *window;
};
}

/// What a person takes for granted: nothing is lost, nothing starts by accident, and everything is where it was.
class HandlingTests : public QObject {
    Q_OBJECT
    std::unique_ptr<Pages> p;
    MediaItem still(const QString &name, const QColor &c = Qt::darkCyan) { const QString f = p->b.file(name + QStringLiteral(".png")); make::picture(f, c, {320, 180}); return p->b.item(f, Kind::Image); }
    MediaItem song(const QString &name, double seconds = 5, PlaybackMode m = PlaybackMode::Next) { return p->b.item(p->b.tone(name + QStringLiteral(".wav"), seconds), Kind::Audio, [m](MediaItem &i) { i.playback = m; }); }
    QString onAir() const { return p->b.now().value_or(QString()); }
    QString heard() const { return p->b.track().value_or(QString()); }
    UndoHub &undo() { return *p->b.context->undo(); }
    template<class T> static QString names(const QList<T> &l) { QStringList r; for (const auto &i : l) r.append(i.name); return r.join(u','); }
    QString inside(const QUuid &list) const { return names(p->b.library.playlist(list)->items); }
    QVariantMap row(const QString &menu, const QString &what, const QString &title)
    {
        for (const auto &r : p->desk->rows(menu, what)) if (r.toMap()[QStringLiteral("title")] == title) return r.toMap();
        return {};
    }
    void press(const QVariantMap &r) { p->desk->run(r[QStringLiteral("id")].toInt()); }
    static std::unique_ptr<QMimeData> playlist(const QUuid &id)
    {
        mediaui::Bin::setDragged({}, id);
        auto m = std::make_unique<QMimeData>();
        m->setData(QStringLiteral("application/x-amvon-media-playlist"), text(id).toLatin1());
        return m;
    }
    static QPointF low(QQuickItem *i) { return i->mapToScene(QPointF(i->width() / 2, i->height() * 0.8)); }
    static QPointF high(QQuickItem *i) { return i->mapToScene(QPointF(i->width() / 2, i->height() * 0.2)); }
private slots:
    void init() { p = std::make_unique<Pages>(); }
    void cleanup() { mediaui::Bin::setDragged({}); const auto l = p->warnings; p.reset(); QCOMPARE(l.join(u'\n'), QString()); }

    void spaceIsForTheSlidesWhateverWasClicked()
    {
        const auto list = p->b.bin({still("One"), still("Two", Qt::darkRed)});
        p->b.bin({song("a"), song("b")}, true);
        Slides slides(&p->window);
        for (const char *view : {"Show as list", "Show as grid"}) {
            slides.keys.clear();
            p->open("MediaBin", {1000, 240});
            QVERIFY(soon([&] { return p->has("Two"); }));
            p->click("Two");
            for (const int k : {Qt::Key_Space, Qt::Key_PageDown, Qt::Key_PageUp}) p->key(k);
            p->key(Qt::Key_V, {}, QStringLiteral("v"));
            p->key(Qt::Key_3, {}, QStringLiteral("3"));
            QCOMPARE(slides.keys, (QList<int>{Qt::Key_Space, Qt::Key_PageDown, Qt::Key_PageUp, Qt::Key_V, Qt::Key_3}));
            QCOMPARE(onAir(), "Two");
            // Its own keys stay with it.
            slides.keys.clear();
            p->key(Qt::Key_Left);
            p->key(Qt::Key_Return);
            QCOMPARE(onAir(), "One");
            p->key(Qt::Key_A, Qt::ControlModifier);
            QCOMPARE(p->desk->bin.selection().size(), 2);
            QVERIFY(slides.keys.isEmpty());
            QVERIFY(p->click(view));
        }
        p->open("AudioBin", {330, 400});
        p->click("a");
        QCOMPARE(heard(), "a");
        slides.keys.clear();
        p->key(Qt::Key_Space);
        QCOMPARE(slides.keys, QList<int>{Qt::Key_Space});
        p->key(Qt::Key_Down);
        QCOMPARE(p->desk->tracks.selection().size(), 1);
        QCOMPARE(slides.keys.size(), 1);
        QCOMPARE(inside(list), "One,Two");
    }
    void whatWasRemovedComesBack()
    {
        const auto list = p->b.bin({still("One"), still("Two", Qt::darkRed), still("Three", Qt::darkGreen)});
        const auto before = p->b.library.playlist(list)->items;
        p->open("MediaBin", {1000, 240});
        QVERIFY(soon([&] { return p->has("Two"); }));
        p->click("Two");
        p->key(Qt::Key_Delete);
        QCOMPARE(inside(list), "One,Three");
        QCOMPARE(p->desk->bin.reached(), before[2].id);
        // Something else is changed meanwhile: only the removal is taken back.
        QVERIFY(undo().undo());
        QCOMPARE(inside(list), "One,Two,Three");
        QVERIFY(undo().redo());
        QCOMPARE(inside(list), "One,Three");
        const auto n = p->desk->engine->notice();
        QVERIFY(undo().undo());
        p->click("Three");
        p->key(Qt::Key_Delete);
        QCOMPARE(p->desk->bin.reached(), before[1].id);
        QVERIFY(p->b.context->ui()->notices());
        QCOMPARE(inside(list), "One,Two");
        QVERIFY(undo().undo());
        // A whole playlist asks, and comes back too.
        const auto ask = row(QStringLiteral("place"), text(list), QStringLiteral("Delete…"));
        QVERIFY(!ask.isEmpty());
        const auto q = p->desk->run(ask[QStringLiteral("id")].toInt());
        QCOMPARE(q[QStringLiteral("title")].toString(), "Delete the playlist “List”?");
        QVERIFY(p->b.library.playlist(list));
        p->desk->answer(q[QStringLiteral("id")].toInt());
        QVERIFY(!p->b.library.playlist(list));
        QVERIFY(undo().undo());
        QCOMPARE(inside(list), "One,Two,Three");
        Q_UNUSED(n)
    }
    void changesOfAnItemAreTakenBack()
    {
        const auto list = p->b.bin({p->b.item(p->b.clip("Waves.mp4", 3))});
        const auto item = [&] { return p->b.library.playlist(list)->items[0]; };
        p->b.engine->inspect(item().id);
        auto &x = p->desk->inspector;
        x.fields()->setProperty("volume", 0.5);
        x.fields()->setProperty("volume", 0.4);
        x.addMarker();
        QCOMPARE(item().settings().markers.size(), 1);
        const auto marker = text(item().settings().markers[0].id);
        x.setMarkerName(marker, QStringLiteral("Chorus"));
        x.removeMarker(marker);
        QVERIFY(item().settings().markers.isEmpty());
        QCOMPARE(undo().undoName(), "Delete marker");
        QVERIFY(undo().undo());
        QCOMPARE(item().settings().markers.value(0).name, "Chorus");
        QVERIFY(undo().undo());
        QVERIFY(undo().undo());
        QVERIFY(item().settings().markers.isEmpty());
        QCOMPARE(item().volume, 0.4);
    }
    void shiftNeverPlays()
    {
        const auto one = p->b.bin({still("One"), still("Two", Qt::darkRed)});
        const auto other = p->b.bin({still("Three", Qt::darkGreen), still("Four", Qt::darkBlue), still("Five", Qt::darkMagenta)});
        auto &bin = p->desk->bin;
        bin.choose(one);
        p->open("MediaBin", {1000, 240});
        QVERIFY(soon([&] { return p->has("One"); }));
        p->click("One");
        QCOMPARE(onAir(), "One");
        bin.choose(other);
        p->settle(20);
        p->click("Four", Qt::LeftButton, Qt::ShiftModifier);
        QCOMPARE(onAir(), "One");
        QCOMPARE(bin.selection().size(), 1);
        p->click("Five", Qt::LeftButton, Qt::ShiftModifier);
        QCOMPARE(bin.selection().size(), 2);
        // The other way round it begins at the same one.
        p->click("Three", Qt::LeftButton, Qt::ShiftModifier);
        QCOMPARE(bin.selection().size(), 2);
        // The keys take away again what they took in.
        p->key(Qt::Key_Right, Qt::ShiftModifier);
        QCOMPARE(bin.selection().size(), 1);
        QCOMPARE(onAir(), "One");
        p->key(Qt::Key_Escape);
        QVERIFY(bin.selection().isEmpty());
    }
    void playlistsCanBeLast()
    {
        auto &l = p->b.library;
        const auto a = l.addPlaylist(QStringLiteral("A"), false), b = l.addPlaylist(QStringLiteral("B"), false), c = l.addPlaylist(QStringLiteral("C"), false);
        p->open("MediaBin", {1000, 300});
        QVERIFY(soon([&] { return p->has("C"); }));
        const auto d = playlist(a);
        p->hold(d.get(), low(p->find("C")));
        p->shot("place-last");
        QVERIFY(p->drop(d.get(), low(p->find("C"))));
        QCOMPARE(names(l.playlists(false)), "B,C,A");
        QVERIFY(undo().undo());
        QCOMPARE(names(l.playlists(false)), "A,B,C");
        QVERIFY(p->drop(d.get(), high(p->find("C"))));
        QCOMPARE(names(l.playlists(false)), "B,A,C");
        // In a folder it gets the place it was given there.
        l.changePlaylist(c, [](auto &x) { x.folder = QStringLiteral("Camp"); });
        l.changePlaylist(b, [](auto &x) { x.folder = QStringLiteral("Camp"); });
        p->settle(20);
        QVERIFY(p->drop(d.get(), low(p->find("B"))));
        QCOMPARE(l.playlist(a)->folder, QStringLiteral("Camp"));
        QCOMPARE(names(l.playlists(false)), "B,A,C");

        const auto x = l.addDJ(QStringLiteral("X"), {}), y = l.addDJ(QStringLiteral("Y"), {});
        l.addDJ(QStringLiteral("Z"), {});
        p->open("DJPanel", {380, 620});
        const auto e = playlist(x);
        p->hold(e.get(), low(p->find("Z")));
        p->shot("pad-last");
        QVERIFY(p->drop(e.get(), low(p->find("Z"))));
        QCOMPARE(names(l.djPlaylists()), "Y,Z,X");
        // What is dropped into a playlist goes into it wherever it lands.
        mediaui::Bin::setDragged({});
        QMimeData f;
        f.setUrls({QUrl::fromLocalFile(p->b.tone("new.wav", 0.5))});
        QVERIFY(p->drop(&f, low(p->find("Y"))));
        QVERIFY(soon([&] { return inside(y) == u"new"; }));
    }
    void aTrackIsFoundAndStartedFromTheKeyboard()
    {
        p->b.bin({song("Aria"), song("Waltz"), song("Ballad")}, true);
        p->open("AudioBin", {330, 400});
        QVERIFY(soon([&] { return p->has("Waltz"); }));
        QVERIFY(p->click("Search tracks"));
        p->settle(20);
        p->type("wal");
        auto &tracks = p->desk->tracks;
        QCOMPARE(tracks.items()->count(), 1);
        p->shot("audio-search");
        p->key(Qt::Key_Return); // to the first one that was found
        p->key(Qt::Key_Return); // starts it
        QVERIFY(soon([&] { return heard() == "Waltz"; }));
        // Esc empties the field first, then puts it away.
        QVERIFY(p->click("Search tracks"));
        QVERIFY(p->has("Clear search"));
        p->key(Qt::Key_Escape);
        QCOMPARE(tracks.items()->count(), 3);
        QVERIFY(!p->has("Clear search"));
        const auto isOpen = [&] { return p->names().count(QStringLiteral("Search tracks")) == 2; }; // the button and the field
        QVERIFY(isOpen());
        p->key(Qt::Key_Escape);
        QVERIFY(!isOpen());
        p->b.live.clear(OutputLayer::Audio);
    }
    void itemsLandWhereTheLineIs()
    {
        const auto list = p->b.bin({still("One"), still("Two", Qt::darkRed), still("Three", Qt::darkGreen)});
        const auto first = p->b.library.playlist(list)->items[0].id;
        QMimeData m;
        m.setData(QString::fromLatin1(DragKind::mediaItem), "{}");
        for (const char *view : {"Show as list", "Show as grid"}) {
            const bool isList = QByteArray(view) == "Show as grid";
            p->open("MediaBin", {1000, 260});
            QVERIFY(soon([&] { return p->has("Three"); }));
            mediaui::Bin::setDragged({first});
            const auto free = isList ? QPointF(600, 220) : QPointF(800, 120);
            p->hold(&m, free);
            p->shot(isList ? QStringLiteral("item-last-list") : QStringLiteral("item-last"));
            QVERIFY(p->drop(&m, free));
            QCOMPARE(inside(list), "Two,Three,One");
            mediaui::Bin::setDragged({first});
            QVERIFY(p->drop(&m, isList ? high(p->find("Two")) : p->find("Two")->mapToScene(QPointF(10, 30))));
            QCOMPARE(inside(list), "One,Two,Three");
            QVERIFY(p->click(view));
        }
    }
    void editingDoesNotPlay()
    {
        p->b.bin({still("One"), still("Two", Qt::darkRed)});
        p->open("MediaBin", {1000, 240});
        QVERIFY(soon([&] { return p->has("Two"); }));
        auto *card = p->find("Two");
        const auto corner = card->mapToScene(QPointF(card->width(), 0));
        p->mouse(QEvent::MouseMove, corner + QPointF(-60, 50));
        p->settle(20);
        p->shot("edit-badge");
        // The badge itself, and the place around it where a hurried hand lands.
        for (const auto &at : {QPointF(-15, 15), QPointF(-4, 5), QPointF(-28, 28)}) {
            p->b.engine->inspect({});
            p->mouse(QEvent::MouseMove, corner + at);
            p->settle(20);
            p->click(corner + at);
            QCOMPARE(p->b.engine->inspected(), QUuid(p->desk->bin.items()->keyAt(1)));
            QCOMPARE(onAir(), QString());
        }
    }
    void afterThisTrackWhateverItsEnd_data()
    {
        QTest::addColumn<int>("mode");
        QTest::newRow("loop") << int(PlaybackMode::Loop);
        QTest::newRow("once") << int(PlaybackMode::Stop);
        QTest::newRow("next") << int(PlaybackMode::Next);
    }
    void afterThisTrackWhateverItsEnd()
    {
        QFETCH(int, mode);
        const auto one = song("one", 1.2, PlaybackMode(mode)), two = song("two"), three = song("three"), four = song("four");
        p->b.bin({one, two, three, four}, true);
        // Without a track there is nothing to wait for.
        QCOMPARE(row(QStringLiteral("track"), text(four.id), QStringLiteral("Play after this track"))[QStringLiteral("enabled")].toBool(), false);
        QVERIFY(p->b.start(one));
        const auto later = row(QStringLiteral("track"), text(four.id), QStringLiteral("Play after this track"));
        QVERIFY(later[QStringLiteral("enabled")].toBool());
        press(later);
        QCOMPARE(p->b.engine->upNext(), QList<QUuid>{four.id});
        QVERIFY(!row(QStringLiteral("track"), text(four.id), QStringLiteral("Do not play next")).isEmpty());
        QVERIFY(soon([&] { return heard() == u"four"; }));
        QVERIFY(p->b.engine->upNext().isEmpty());
    }
    void afterThisTrackInTheDJToo()
    {
        const auto extra = song("extra");
        p->b.bin({extra}, true);
        const auto dj = p->b.library.addDJ(QStringLiteral("Lobby"), {}, false, true, {song("one", 1.2), song("two")});
        p->b.engine->dj.start(dj);
        QVERIFY(soon([&] { return heard() == u"one" && p->b.engine->sound()->isPlaying(); }));
        p->b.engine->playAfter({extra.id});
        QVERIFY(soon([&] { return heard() == u"extra"; }));
        // Called off again, a loop goes on.
        const auto round = song("round", 1, PlaybackMode::Loop);
        p->b.bin({round}, true);
        QVERIFY(p->b.start(round));
        p->b.engine->playAfter({extra.id});
        p->b.engine->unqueue({extra.id});
        pause(1.6);
        QCOMPARE(heard(), "round");
        QVERIFY(p->b.engine->sound()->isPlaying());
    }
    void nothingIsForgottenAtTheNextStart()
    {
        auto &l = p->b.library;
        const auto a = l.addPlaylist(QStringLiteral("A"), false), b = l.addPlaylist(QStringLiteral("B"), true);
        l.changePlaylist(a, [](auto &x) { x.folder = QStringLiteral("Camp"); });
        p->desk->bin.choose(a);
        p->desk->tracks.choose(b);
        p->desk->bin.toggleFolder(QStringLiteral("Camp"));
        const auto rows = [](mediaui::MediaDesk &d) { QStringList r; for (const auto &x : d.bin.places()->rows()) r.append(x.values[1].toString()); return r; };
        {
            mediaui::MediaDesk again(p->b.engine.get());
            QCOMPARE(again.bin.currentID(), a);
            QCOMPARE(again.tracks.currentID(), b);
            QVERIFY(!rows(again).contains(u"A") && rows(again).contains(u"Camp"));
        }
        // A folder keeps the state it was in when it gets another name, and its playlists stay when it goes.
        const auto ask = row(QStringLiteral("folder"), QStringLiteral("Camp"), QStringLiteral("Rename folder…"));
        p->desk->answer(p->desk->run(ask[QStringLiteral("id")].toInt())[QStringLiteral("id")].toInt(), QStringLiteral("Summer"));
        QCOMPARE(l.playlist(a)->folder, QStringLiteral("Summer"));
        QVERIFY(!rows(*p->desk).contains(u"A") && rows(*p->desk).contains(u"Summer"));
        press(row(QStringLiteral("folder"), QStringLiteral("Summer"), QStringLiteral("Remove folder, keep playlists")));
        QVERIFY(!l.playlist(a)->folder);
        QVERIFY(undo().undo());
        QCOMPARE(l.playlist(a)->folder, QStringLiteral("Summer"));
    }
    void menusSayWhatTheyWouldDo()
    {
        QSettings().remove(QStringLiteral("Layout/tool"));
        QTemporaryDir folder;
        Workspace w(files::standard(folder.filePath(QStringLiteral("Workspace"))));
        AppContext c(&w);
        c.ui()->setTool(QStringLiteral("dj"));
        auto module = makeMediaAudio();
        module->activate(&c);
        const auto item = [&](const QString &title) {
            for (const auto &m : c.ui()->menus()) for (const auto &i : m.toMap()[QStringLiteral("items")].toList()) if (i.toMap()[QStringLiteral("title")] == title) return i.toMap();
            return QVariantMap();
        };
        const auto works = [&](const char *t) { return item(QString::fromUtf8(t))[QStringLiteral("enabled")].toBool(); };
        for (const char *t : {"Play media", "Jump back in media", "Next marker in media", "Go back to the media before", "Play the web video", "Play audio", "Next track", "Edit selected media…", "Find missing files…"})
            QVERIFY2(!item(QString::fromUtf8(t)).isEmpty() && !works(t), t);
        QVERIFY(works("Start recording") && works("Hide the list of playlists") && works("Show the web page on screen"));
        c.ui()->activate(item(QStringLiteral("Hide the list of playlists"))[QStringLiteral("id")].toString());
        QVERIFY(works("Show the list of playlists"));
        const MediaItem i(QStringLiteral("a"), p->b.tone("a.wav", 4), Kind::Audio);
        c.commands()->run(Command::audio(i));
        QVERIFY(soon([&] { return works("Pause audio"); }));
        QVERIFY(works("Next track") && !works("Jump back in media"));
        c.commands()->run(Command::clear(OutputLayer::Audio));
        module->finish();
        module.reset();
        QCOMPARE(QSettings().value(QStringLiteral("Layout/tool")).toString(), QString());
        c.ui()->setTool(QStringLiteral("audio"));
        UIRegistry later;
        later.keepTool();
        QCOMPARE(later.tool(), "audio");
        QSettings().remove(QStringLiteral("Layout/tool"));
    }
    void deletingADJPlaylistAsks()
    {
        const auto id = p->b.library.addDJ(QStringLiteral("Lobby"), {});
        p->desk->dj.showPlaylist(id);
        p->desk->dj.setShowsRules(true);
        p->open("DJPanel", {380, 760});
        p->shot("dj-rules");
        p->click("Delete playlist…");
        p->fade();
        QVERIFY(p->b.library.playlist(id));
        p->shot("dj-delete");
        p->click("Delete playlist");
        p->fade();
        QVERIFY(!p->b.library.playlist(id));
        QVERIFY(p->desk->dj.open().isEmpty());
        QVERIFY(undo().undo());
        QVERIFY(p->b.library.playlist(id));
    }
};
AMVON_TEST(HandlingTests)
#include "HandlingTests.moc"
