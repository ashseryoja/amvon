#include "Room.h"

using namespace amvon;
using namespace amvon::tests;

static LookSpec::Screen only(LayerSet l) { LookSpec::Screen s; s.layers = l; return s; }

class LooksPageTests : public QObject {
    Q_OBJECT
private slots:
    void liveChangesDoNotTouchTheSavedLook()
    {
        Room r;
        auto &l = r.looks;
        const auto id = r.place.screen();
        const auto saved = r.ws.looks.items()[0];
        l.editLive([&](LookSpec &x) { x.screens.insert(id, only({OutputLayer::Media})); });
        QVERIFY(l.isEdited());
        QCOMPARE(r.context.look().screen(id).layers, LayerSet({OutputLayer::Media}));
        QCOMPARE(r.ws.looks.items(), QList<LookSpec>{saved});
        l.revert();
        QVERIFY(!l.isEdited());
        QCOMPARE(r.context.look(), saved);
        l.editLive([&](LookSpec &x) { x.screens.insert(id, only({OutputLayer::Media})); });
        const auto n = l.saveLiveAs("Media only");
        QCOMPARE(l.presets().size(), 2);
        QCOMPARE(r.place.live.look(), n);
        QVERIFY(!l.isEdited());
        QCOMPARE(l.presets()[0], saved);
        l.editLive([](LookSpec &x) { x.transition.kind = Transition::Kind::Cut; });
        l.saveLive();
        QCOMPARE(l.presets()[1].transition.kind, Transition::Kind::Cut);
        QVERIFY(!l.isEdited());
    }
    void editingTheSavedLookLeavesTheScreensAlone()
    {
        Room r;
        const auto id = r.place.screen();
        const auto before = r.context.look();
        r.looks.edit(before.id, [&](LookSpec &x) { x.screens.insert(id, only({})); });
        QCOMPARE(r.context.look(), before);
        QVERIFY(r.looks.isEdited()); // still as it was, now different from the saved one
        r.context.commands()->run(Command::look(before.id));
        QCOMPARE(r.context.look().screen(id).layers, LayerSet());
        QVERIFY(!r.looks.isEdited());
    }
    void createDuplicateRenameDelete()
    {
        Room r;
        auto &l = r.looks;
        const auto first = l.presets()[0].id;
        const auto a = l.create();
        const auto b = *l.duplicate(a);
        l.rename(b, "  Talk ");
        l.rename(b, " ");
        QCOMPARE(l.presets()[2].name, "Talk");
        QCOMPARE(l.presets()[1].name, "New Look");
        l.use(b);
        const auto shown = r.context.look();
        l.remove(b);
        QCOMPARE(r.context.look(), shown); // deleting what is on air changes nothing there
        QVERIFY(!l.preset());
        l.remove(a);
        l.remove(first);
        QCOMPARE(l.presets().size(), 1); // the last one stays
        QCOMPARE(l.presets()[0].id, first);
    }
    void changesOfLooksAreTakenBack()
    {
        Room r;
        auto &l = r.looks;
        const auto first = l.presets()[0];
        const auto id = r.screen(0).id;
        const auto hide = [&](LookSpec &x) { auto s = x.screen(id); s.layers.remove(OutputLayer::Slide); x.screens.insert(id, s); };
        l.editLive(hide);
        QVERIFY(l.isEdited());
        l.saveLive();
        QVERIFY(!l.isEdited() && !(l.presets()[0] == first));
        QVERIFY(l.undo.undo()); QVERIFY(l.isEdited()); QCOMPARE(l.presets()[0], first);
        QVERIFY(l.undo.undo()); QVERIFY(!l.isEdited());
        // Another Look went on air since: what was changed there stays away from the screens.
        const auto other = l.create();
        l.use(first.id);
        l.editLive(hide);
        l.use(other);
        QVERIFY(l.undo.undo());
        QCOMPARE(r.context.live()->look(), other);
        QVERIFY(!l.isEdited());
    }
    void theLastLookComesBack()
    {
        QTemporaryDir folder;
        QUuid id;
        {
            Workspace ws(folder.path());
            AppContext c(&ws);
            Store<ScreensPreferences> p(ws.settingsPath("p"), {ScreensPreferences()});
            LookController l(&c, &p);
            id = l.create();
            l.use(id);
            l.editLive([](LookSpec &x) { x.transition = {Transition::Kind::Wipe, 3}; });
            QCoreApplication::processEvents();
            p.save();
            ws.looks.save();
        }
        Workspace ws(folder.path());
        AppContext c(&ws);
        Store<ScreensPreferences> p(ws.settingsPath("p"), {});
        LookController l(&c, &p);
        QCOMPARE(c.live()->look(), id);
        QVERIFY(l.isEdited());
        QCOMPARE(c.look().transition, (Transition{Transition::Kind::Wipe, 3}));
    }
    void thePageChangesWhatIsChosen()
    {
        Room r;
        auto *p = r.model.looks();
        const auto id = text(r.place.screen());
        QVERIFY(p->look()["isLive"].toBool());
        QVERIFY(!p->shown().isValid());
        QVERIFY(p->columns()->at(0)["timers"].toBool());
        p->toggle(id, "timers"); r.settle();
        QVERIFY(!p->columns()->at(0)["timers"].toBool());
        QVERIFY(p->look()["edited"].toBool() && p->look()["canUndo"].toBool());
        QVERIFY(r.ws.looks.items()[0].screen(r.place.screen()).layers.contains(OutputLayer::Timers)); // the saved one waits for Save
        p->undo(); r.settle();
        QVERIFY(!p->look()["edited"].toBool());
        p->create(); r.settle();
        QVERIFY(!p->look()["isLive"].toBool()); // the new one is open, the screens stay as they are
        QVERIFY(p->shown().isValid());
        p->toggle(id, "slide"); r.settle();
        QVERIFY(r.context.look().screen(r.place.screen()).layers.contains(OutputLayer::Slide));
        p->rename("Quiet");
        p->setTransition({{"kind", int(Transition::Kind::Zoom)}, {"duration", 2.5}});
        p->makeLive(); r.settle();
        QCOMPARE(r.context.look().name, "Quiet");
        QCOMPARE(r.context.look().transition, (Transition{Transition::Kind::Zoom, 2.5}));
        QVERIFY(!r.context.look().screen(r.place.screen()).layers.contains(OutputLayer::Slide));
        QCOMPARE(column(p->presets(), "live"), QStringList({"false", "true"}));
    }
    void masksThemesAndTransitionsAreChosenInMenus()
    {
        Room r;
        const auto ref = theme(r.ws);
        MaskSpec m;
        m.name = "Round";
        m.slide = maskart::empty({}).raw.encoded();
        r.ws.masks.set({m});
        auto *p = r.model.looks();
        const auto id = r.place.screen();
        QVERIFY(r.pick("lookMask", "Round", text(id))); r.settle();
        QCOMPARE(r.shownOn(id).mask, m.id);
        QCOMPARE(p->columns()->at(0)["mask"].toString(), "Round");
        p->readThemes();
        QVERIFY(r.pick("lookTheme", "Evening/Two languages", text(id)) || r.pick("lookTheme", "Evening", text(id)));
        QCOMPARE(r.shownOn(id).theme, ref);
        p->setTransition({{"kind", int(Transition::Kind::Cut)}}); r.settle();
        QCOMPARE(p->look()["transition"].toMap()["kind"].toInt(), int(Transition::Kind::Cut));
        QVERIFY(r.pick("lookMask", "None", text(id)));
        QVERIFY(!r.shownOn(id).mask);
    }
    void theMenuInTheBarUsesALook()
    {
        Room r;
        const auto id = r.looks.create();
        r.looks.rename(id, "Talk"); r.settle();
        QVERIFY(r.pick("looks", "Talk")); r.settle();
        QCOMPARE(r.place.live.look(), id);
        QCOMPARE(r.ticked("looks"), "Talk");
        QCOMPARE(r.model.looks()->live()["name"].toString(), "Talk");
    }
    void aTranslationHiddenByTheThemeIsReported()
    {
        Room r;
        const auto t = *r.ws.themeSlide(theme(r.ws));
        QCOMPARE(themefit::outside(t), (QList<themefit::Outside>{{"Second", 1}}));
        const auto song = r.context.documents()->document(tests::song(r.ws))->sequence();
        const auto over = themefit::overflows(t, song);
        QCOMPARE(over.size(), 1);
        QCOMPARE(over[0].position, 4);
        QCOMPARE(over[0].box, "Main");
        QCOMPARE(over[0].group, "Chorus");
        QVERIFY(over[0].excess > 1.2);
    }
    void shrinkingChangesOnlyThatAndKeepsACopy()
    {
        Room r;
        const auto ref = theme(r.ws);
        const QString file = r.ws.themesPath() + "/" + ref.theme + "/Theme";
        const auto old = *files::read(file);
        const auto song = r.context.documents()->document(tests::song(r.ws))->sequence();
        QCOMPARE(themefit::turnOnShrinking(ref, r.ws), QString());
        const auto t = *r.ws.themeSlide(ref);
        for (const auto &e : t.elements()) QCOMPARE(e.textScaling(), ProElement::Scaling::FontDown);
        QVERIFY(themefit::overflows(t, song).isEmpty());
        auto back = *ProTheme::parse(*files::read(file));
        auto s = back.slides[0].slide();
        auto l = s.elements();
        for (auto &e : l) e.setTextScaling(ProElement::Scaling::None);
        s.setElements(l);
        back.slides[0].setSlide(s);
        QCOMPARE(back.encoded(), old); // everything else is byte for byte the same
        const auto copies = QDir(r.ws.backupsPath()).entryList({"Theme *"}, QDir::Files);
        QCOMPARE(copies.size(), 1);
        QCOMPARE(*files::read(r.ws.backupsPath() + "/" + copies[0]), old);
        QVERIFY(!themefit::turnOnShrinking({ref.theme, "none"}, r.ws).isEmpty());
    }
    void thePageGivesAdvice()
    {
        Room r;
        const auto id = r.place.screen();
        r.looks.editLive([&](LookSpec &x) { auto s = x.screen(id); s.theme = theme(r.ws); x.screens.insert(id, s); });
        auto *d = r.context.documents()->document(tests::song(r.ws));
        r.context.documents()->setCurrent(d);
        auto *p = r.model.looks();
        p->setProperty("active", true);
        p->checkNow();
        QTRY_COMPARE_WITH_TIMEOUT(p->checks()->count(), 2, 5000);
        const auto rows = column(p->checks(), "text");
        QVERIFY(rows.join(' ').contains("Second"));
        QCOMPARE(p->overflows(text(id)).size(), 1);
        QVERIFY(p->overflows(text(id))[0].toMap()["slide"].isValid());
        p->shrink(text(id));
        QTRY_VERIFY_WITH_TIMEOUT(p->overflows(text(id)).isEmpty(), 5000);
    }
};
AMVON_TEST(LooksPageTests)
#include "LooksPageTests.moc"
