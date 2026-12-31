#include "Core/Feature.h"
#include "Tests.h"
#include <QJsonDocument>
#include <QKeyEvent>
#include <QSignalSpy>
using namespace amvon;

struct Place {
    QTemporaryDir dir;
    Workspace ws{dir.path()};
    AppContext context{&ws};
    PresentationDocument *song(const QString &name, int slides = 3)
    {
        auto *d = context.documents()->create(name, ws.libraries().first());
        d->edit("Make", [&](ProPresentation &p) { for (int i = 1; i < slides; ++i) { const auto c = ProCue::blank(); p.cues.append(c); p.groups[0].setCueIDs(p.groups[0].cueIDs() + QStringList{c.id()}); } });
        return d;
    }
};

class CoreTests : public QObject {
    Q_OBJECT
    template<class T> static void roundTrip(const char *name)
    {
        QFile f(amvon::tests::data(QStringLiteral("golden/%1.json").arg(QLatin1String(name))));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const auto j = QJsonDocument::fromJson(f.readAll());
        QVERIFY(j.isArray());
        QList<T> l;
        QVERIFY2(json::read(QJsonValue(j.array()), l), name);
        const auto back = json::write(l).toArray();
        if (back != j.array()) for (int i = 0; i < back.size(); ++i) if (back[i] != j.array()[i]) qWarning().noquote() << "wrote" << QJsonDocument(back[i].toObject()).toJson() << "expected" << QJsonDocument(j.array()[i].toObject()).toJson();
        QCOMPARE(back, j.array());
    }
private slots:
    /// The files in golden/ were written by the Mac app and hold every kind of value.
    void settingsOfTheMacApp()
    {
        roundTrip<MacroSpec>("macros"); roundTrip<Playlist>("playlists"); roundTrip<MediaPlaylist>("media"); roundTrip<TimerSpec>("timers"); roundTrip<PropSpec>("props"); roundTrip<ClearGroupSpec>("clear-groups");
        roundTrip<ScreenSpec>("screens"); roundTrip<LookSpec>("looks"); roundTrip<MaskSpec>("masks"); roundTrip<StageLayoutSpec>("stage-layouts"); roundTrip<NamedColor>("groups"); roundTrip<MediaRules>("media-rules");
    }
    void missingFieldsKeepDefaults()
    {
        MediaPlaylist p;
        QVERIFY(json::read(QJsonObject{{"name", "A"}, {"dj", QJsonObject{{"ending", "back"}}}}, p));
        QCOMPARE(p.dj->crossfade, 2.0); QCOMPARE(p.dj->ending, DJRules::Ending::Back);
        QVERIFY(!json::read(QJsonObject{{"kind", "smell"}}, *std::make_unique<Transition>()));
    }
    void unreadableListsAreSetAside()
    {
        QTemporaryDir d;
        files::write(d.filePath("Settings/timers.json"), "{broken");
        { Workspace ws(d.path()); QVERIFY(ws.timers.items().isEmpty()); TimerSpec t; t.name = "A"; ws.timers.set({t}); ws.flush(); }
        QCOMPARE(QDir(d.filePath("Settings")).entryList({"timers.json.unreadable-*"}).size(), 1);
        Workspace again(d.path());
        QCOMPARE(again.timers.items().size(), 1);
    }
    void defaultsKeepTheirIdentifiers()
    {
        QTemporaryDir d;
        QUuid a, b;
        { Workspace w(d.path()); a = w.screens.items().first().id; }
        { Workspace w(d.path()); b = w.screens.items().first().id; }
        QCOMPARE(a, b);
    }
    void namesForFiles()
    {
        QCOMPARE(files::safeName("a/b:c?"), QStringLiteral("a-b-c-"));
        QCOMPARE(files::safeName("con"), QStringLiteral("_con"));
        QCOMPARE(files::safeName("Song. "), QStringLiteral("Song"));
        QCOMPARE(files::safeName(" ... "), QStringLiteral("Untitled"));
        QVERIFY(files::before("Song 2", "song 10"));
        QVERIFY(files::same("/tmp/A.pro", "/tmp/x/../a.pro"));
    }
    void editUndoSave()
    {
        Place p;
        auto *d = p.song("One", 1);
        QVERIFY(d->save());
        d->edit("Rename", [](ProPresentation &c) { c.setName("Two"); });
        QVERIFY(d->canUndo()); QCOMPARE(d->undoName(), QStringLiteral("Rename"));
        d->undo(); QCOMPARE(d->content().name(), QStringLiteral("One")); QVERIFY(d->canRedo());
        d->redo(); QCOMPARE(d->content().name(), QStringLiteral("Two"));
        QVERIFY(d->save());
        QCOMPARE(ProPresentation::parse(*files::read(d->path()))->name(), QStringLiteral("Two"));
        QCOMPARE(QDir(p.ws.backupsPath()).entryList({"One*.pro"}).size(), 1); // one copy per session, made before the first save
    }
    void foreignChangesAreNotOverwritten()
    {
        Place p;
        auto *d = p.song("One", 1);
        QVERIFY(d->save());
        ProPresentation other = d->content(); other.setName("Other"); files::write(d->path(), other.encoded());
        d->edit("Rename", [](ProPresentation &c) { c.setName("Mine"); });
        QVERIFY(!d->save()); QVERIFY(d->error().contains("changed by another program"));
        QCOMPARE(ProPresentation::parse(*files::read(d->path()))->name(), QStringLiteral("Other"));
        QVERIFY(d->reloadFromDisk()); QCOMPARE(d->content().name(), QStringLiteral("Other"));
    }
    void showingSlides()
    {
        Place p;
        auto *d = p.song("One");
        auto *live = p.context.live();
        QSignalSpy settled(live, &LiveState::settled), shown(&p.context, &AppContext::didShow), end(&p.context, &AppContext::reachedEnd);
        p.context.documents()->setCurrent(d);
        QVERIFY(p.context.commands()->run(Command::nextSlide()));
        QCOMPARE(live->slideIndex(), 0); QCOMPARE(live->slide()->total, 3); QVERIFY(live->slide()->next);
        QCOMPARE(live->slideTitle(), "One"); QVERIFY2(live->slidePlace().endsWith("1 of 3"), qPrintable(live->slidePlace()));
        QVERIFY(p.context.commands()->perform({{"nextSlide", QJsonObject()}}));
        QVERIFY(p.context.commands()->run(Command::nextSlide()));
        QCOMPARE(live->slideIndex(), 2); QVERIFY(!live->slide()->next);
        QVERIFY(!p.context.commands()->run(Command::nextSlide()));
        QCOMPARE(end.size(), 1); QCOMPARE(shown.size(), 3);
        QTRY_COMPARE(settled.size(), 1); // once for the whole burst
        QCOMPARE(live->activeLayers(), QStringList{"slide"});
        p.context.commands()->run(Command::clearAll());
        QVERIFY(!live->slide()); QCOMPARE(live->slideTitle() + live->slidePlace(), QString());
    }
    void disabledSlidesAreSkipped()
    {
        Place p;
        auto *d = p.song("One");
        d->edit("Disable", [](ProPresentation &c) { c.cues[1].setEnabled(false); });
        p.context.commands()->step(1, d, false); p.context.commands()->step(1, d, false);
        QCOMPARE(p.context.live()->slideIndex(), 2);
    }
    void announcementsHaveTheirOwnLayer()
    {
        Place p;
        auto *a = p.song("News", 1); a->edit("Layer", [](ProPresentation &c) { c.setAnnouncement(true); });
        auto *b = p.song("Song", 1);
        p.context.commands()->show(b->sequence()[0].cue.id(), b); p.context.commands()->show(a->sequence()[0].cue.id(), a);
        QVERIFY(p.context.live()->slide()); QVERIFY(p.context.live()->announcement());
    }
    void actionsOfASlide()
    {
        Place p;
        PropSpec prop; prop.name = "Logo"; p.ws.props.set({prop});
        TimerSpec t; t.name = "Count"; t.kind = TimerSpec::Kind::elapsed(2, 9); p.ws.timers.set({t});
        const Command all[] = {Command::prop(prop.id, true), Command::clear(OutputLayer::Media), Command::clear(OutputLayer::Announcements), Command::clearAll(), Command::adjustTimer(t.id, 15), Command::timer(t.id, Command::TimerCommand::Stop), Command::clearGroup(p.ws.clearGroups.items()[0].id), Command::look(p.ws.looks.items()[0].id)};
        for (const auto &c : all) {
            const auto a = actions::action(c, p.ws);
            QVERIFY(a);
            const auto back = actions::commands(ProAction(*WireMessage::parse(a->raw.encoded())), p.context);
            QCOMPARE(back.size(), 1); QVERIFY(back[0] == c);
        }
        const auto withTimer = *actions::action(Command::timer(t.id, Command::TimerCommand::Start), p.ws);
        p.ws.timers.set({});
        actions::addMissingTimer(withTimer, p.ws);
        QVERIFY(p.ws.timers.items().value(0) == t);
    }
    void mediaOfASlide()
    {
        Place p;
        const QString file = p.dir.filePath("Media/a.mp4");
        files::write(file, "x");
        MediaItem i("a", file, MediaItem::Kind::Video);
        i.scaling = MediaScaling::Stretch; i.inPoint = 1; i.outPoint = 5; i.volume = 0.5;
        auto a = actions::startMedia(i);
        auto back = *actions::mediaItem(a);
        QCOMPARE(back.scaling, MediaScaling::Stretch); QCOMPARE(back.playback, PlaybackMode::Loop); QCOMPARE(back.inPoint, 1.0); QCOMPARE(*back.outPoint, 5.0); QCOMPARE(back.volume, 0.5);
        apply(MediaEnd::Clear, back); back.scaling = MediaScaling::FitWithBlur;
        actions::writeMediaChoices(a, back);
        const auto again = *actions::mediaItem(a);
        QCOMPARE(mediaEnd(again), MediaEnd::Clear); QCOMPARE(again.scaling, MediaScaling::FitWithBlur);
        QCOMPARE(actions::commands(a, p.context).size(), 1);
        QCOMPARE(files::standard(actions::commands(a, p.context)[0].item->path), files::standard(file));
    }
    void labelsKeysAndAdvance()
    {
        auto c = ProCue::blank();
        c.setLabel(ProLabel{"Quiet", ProColor(1, 0, 0)}); c.setHotKey(ProKey::code("b")); c.setAdvance(ProAdvance{ProAdvance::Target::First, 4});
        const ProCue d(*WireMessage::parse(c.raw.encoded()));
        QCOMPARE(d.label()->text, QStringLiteral("Quiet")); QCOMPARE(*ProKey::name(*d.hotKey()), QStringLiteral("B")); QCOMPARE(d.advance()->seconds, 4.0);
        c.setAdvance({}); QVERIFY(!c.advance());
    }
    void macrosRunInOrder()
    {
        Place p;
        PropSpec a, b; p.ws.props.set({a, b});
        MacroSpec m; m.name = "M"; m.commands = {Command::prop(a.id, true), Command::prop(b.id, true), Command::prop(a.id, false), Command::macro(m.id, m.name)};
        p.ws.macros.set({m});
        QVERIFY(p.context.commands()->run(Command::macro("other", "M"))); // it calls itself: the depth ends it
        QCOMPARE(p.context.live()->props(), QList{b.id});
    }
    void linkedFolders()
    {
        QTemporaryDir d;
        Workspace w(d.filePath("Main"));
        QDir().mkpath(d.filePath("Songs of others"));
        const auto linked = [&] { QStringList l; for (const auto &x : w.libraries()) if (x.isExternal) l.append(x.name); return l; };
        w.externalLibraries.set({d.filePath("Songs of others"), d.filePath("Nowhere")});
        w.reloadLibraries();
        QCOMPARE(linked(), QStringList{"Songs of others"});
        QVERIFY(QDir().rmdir(d.filePath("Songs of others")) && QDir().mkpath(d.filePath("Nowhere")));
        w.reloadLibraries();
        QCOMPARE(linked(), QStringList{"Nowhere"});
    }
    void foldersThatMediaPathsStartFrom()
    {
        using S = QStandardPaths;
        const auto at = [](int root) { return AppContext::folder(root); };
        QCOMPARE(at(2), S::writableLocation(S::HomeLocation)); QCOMPARE(at(3), S::writableLocation(S::DocumentsLocation)); QCOMPARE(at(4), S::writableLocation(S::DownloadLocation));
        QCOMPARE(at(5), S::writableLocation(S::MusicLocation)); QCOMPARE(at(6), S::writableLocation(S::PicturesLocation)); QCOMPARE(at(7), S::writableLocation(S::MoviesLocation));
        QCOMPARE(at(11), S::writableLocation(S::DesktopLocation)); QVERIFY(at(0).isEmpty() && at(1).isEmpty() && at(99).isEmpty());
    }
    void shortcuts()
    {
        const KeyShortcut s("Ctrl+Shift+A");
        QCOMPARE(s.keyCode, 0); QCOMPARE(s.keyName(), QStringLiteral("A")); QVERIFY(s.isAllowed()); QVERIFY(s.worksWhileTyping());
        QVERIFY(!KeyShortcut("A").isAllowed()); QVERIFY(KeyShortcut("F5").isAllowed()); QVERIFY(!KeyShortcut("Escape").isAllowed());
        QVERIFY(s.matches(QKeyEvent(QEvent::KeyPress, Qt::Key_A, Qt::ControlModifier | Qt::ShiftModifier)));
        QVERIFY(!s.matches(QKeyEvent(QEvent::KeyPress, Qt::Key_A, Qt::ControlModifier)));
#ifdef Q_OS_WIN
        QCOMPARE(s.title(), QStringLiteral("Ctrl+Shift+A"));
        QVERIFY(s.matches(QKeyEvent(QEvent::KeyPress, 0x0424, Qt::ControlModifier | Qt::ShiftModifier, 0x1E, 0x41, 0))); // the same key with a Russian keyboard
        QVERIFY(!KeyShortcut(18, KeyShortcut::Control).matches(KeyShortcut(18, KeyShortcut::Command)));
        QVERIFY(KeyShortcut(18, KeyShortcut::Control).matches(QKeyEvent(QEvent::KeyPress, Qt::Key_1, Qt::ControlModifier | Qt::AltModifier)));
        QVERIFY(!KeyShortcut(18, KeyShortcut::Control).worksWhileTyping()); // AltGr
#endif
        QCOMPARE(KeyShortcut(18, KeyShortcut::Control).windowsTitle(), QStringLiteral("Ctrl+Alt+1"));
        QCOMPARE(KeyShortcut(18, KeyShortcut::Command).windowsTitle(), QStringLiteral("Ctrl+1"));
    }
    void menus()
    {
        UIRegistry ui;
        int ran = 0; bool allowed = true;
        ui.addMenu("File", "Do", "Ctrl+D", [&] { ++ran; }, [&] { return allowed; });
        ui.setMenu("DJ", "media", {{"Play", "F7", [&] { ran += 10; }}});
        QVERIFY(ui.trigger("Ctrl+D", true)); allowed = false; QVERIFY(!ui.trigger("Ctrl+D", false));
        QVERIFY(ui.trigger("F7", true)); QCOMPARE(ran, 11);
        QCOMPARE(ui.use("F7"), QStringLiteral("Play")); QVERIFY(ui.use("F7", "media").isEmpty());
        ui.setMenu("DJ", "media", {}); QVERIFY(!ui.trigger("F7", false));
        QCOMPARE(ui.menus().size(), 1);
    }
    void presentationsFromAnotherComputer()
    {
        Place p;
        auto *d = p.song("Song", 1);
        QVERIFY(files::same(p.ws.locate("/Users/someone/Library/Amvon/Libraries/Default/Song.pro"), d->path()));
        QCOMPARE(p.ws.locate("/nowhere/x.pro"), QStringLiteral("/nowhere/x.pro"));
    }
};
AMVON_TEST(CoreTests)
#include "CoreTests.moc"
