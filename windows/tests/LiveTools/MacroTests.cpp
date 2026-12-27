#include "Bench.h"

using namespace amvon;

class MacroTests : public QObject {
    Q_OBJECT
private slots:
    void runsInOrder()
    {
        Bench b; const auto t = b.add(Kind::countdown(60));
        QList<Command> ran;
        connect(b.context->commands(), &CommandCenter::performed, this, [&](const Command &c) { ran.append(c); });
        QSignalSpy lit(b.tools.get(), &LiveTools::macroStarted);
        const auto m = b.macro("Start", {b.sign("a"), start(t), Command::clear(OutputLayer::Slide), b.sign("b")});
        QVERIFY(b.run(call(m)));
        QCOMPARE(ran, QList<Command>{call(m)} + m.commands); QCOMPARE(b.signs(), QStringList({"a", "b"})); QCOMPARE(b.phase(t), TimerRun::Phase::Running);
        QCOMPARE(lit.size(), 1); QCOMPARE(lit[0][0].toString(), m.id); QVERIFY(b.problems().isEmpty());
        disconnect(b.context->commands(), nullptr, this, nullptr);
    }
    void findsByIdentifierThenName()
    {
        Bench b; const auto a = b.macro("Lights", {}), c = b.macro("Walk in", {}); const auto &all = b.ws().macros.items();
        const QString other = newProID();
        QCOMPARE(macros::find(a.id.toLower(), "Walk in", all)->id, a.id); // the identifier decides
        QCOMPARE(macros::find(other, "Walk in", all)->id, c.id); QCOMPARE(macros::find("", " walk IN ", all)->id, c.id);
        QVERIFY(!macros::find(other, "", all)); QVERIFY(!macros::find("", "  ", all));
    }
    void songsReachTheirMacro()
    {
        Bench b; auto *d = b.context->documents()->create("Song", b.ws().libraries()[0]); QVERIFY(d);
        b.macro("Lights", {b.sign("on")});
        b.addAction(d, Command::macro(newProID(), "Lights")); // another computer's identifier
        QVERIFY(b.context->commands()->show(d->sequence()[0].cue.id(), d)); QCOMPARE(b.signs(), QStringList("on")); QVERIFY(b.live().slide());
    }
    void reportsAMissingMacroOnce()
    {
        Bench b; const QString id = newProID();
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("“Lights” is missing")); QTest::ignoreMessage(QtWarningMsg, QRegularExpression("“Other” is missing"));
        for (int i = 0; i < 5; ++i) QVERIFY(!b.run(Command::macro(id, "Lights")));
        QCOMPARE(b.problems().size(), 1); QCOMPARE(b.problems()[0].title, "Macro “Lights” is missing");
        b.tools->problemsSeen->dismissAll(); b.run(Command::macro(id, "Lights")); QVERIFY(b.problems().isEmpty()); // dismissed for this show
        b.run(Command::macro(newProID(), "Other")); QCOMPARE(b.problems().size(), 1); b.macro("Other", {}); QVERIFY(b.problems().isEmpty());
    }
    void survivesEndlessCalls()
    {
        Bench b; MacroSpec x, y;
        x.name = "X"; y.name = "Y"; x.commands = {Command::macro(y.id, ""), b.sign("x")}; y.commands = {Command::macro(x.id, ""), Command::macro(y.id, "")};
        b.ws().macros.set({x, y}); QVERIFY(b.run(call(x))); QCOMPARE(b.signs(), QStringList("x")); QCOMPARE(b.problems().size(), 2);
        const auto &all = b.ws().macros.items();
        QVERIFY(macros::loops(x.id, all)); QVERIFY(macros::loops(y.id, all)); const auto z = b.macro("Z", {call(x)}); QVERIFY(!macros::loops(z.id, b.ws().macros.items()));
        QVERIFY(b.run(call(x))); // works again afterwards
    }
    void survivesASlideThatRunsItsOwnMacro()
    {
        Bench b; auto *d = b.context->documents()->create("Song", b.ws().libraries()[0]); const QString cue = d->sequence()[0].cue.id();
        const auto m = b.macro("Back", {Command::slide(d->path(), cue)});
        b.addAction(d, call(m));
        QVERIFY(b.run(call(m))); QCOMPARE(b.live().slideCue(), cue); QCOMPARE(b.problems().size(), 1); QCOMPARE(b.problems()[0].title, "Macro “Back” starts itself");
    }
    void stopsMultiplyingMacros()
    {
        Bench b; QList<MacroSpec> all;
        for (int i = 0; i < 14; ++i) { MacroSpec m; m.name = QStringLiteral("M%1").arg(i); all.append(m); }
        for (int i = 0; i < 13; ++i) all[i].commands = QList<Command>(4, Command::macro(all[i + 1].id, "")); // 4¹³ runs without a limit
        all[13].commands = {b.sign("deep")};
        b.ws().macros.set(all);
        int ran = 0;
        connect(b.context->commands(), &CommandCenter::performed, this, [&] { ++ran; });
        QVERIFY(b.run(call(all[0]))); QVERIFY(ran <= MacroRunner::limit + 1); QVERIFY(!b.problems().isEmpty());
        disconnect(b.context->commands(), nullptr, this, nullptr);
    }
    void skipsDeletedThingsAndGoesOn()
    {
        Bench b;
        const auto m = b.macro("Old", {Command::look(QUuid::createUuid()), start(QUuid::createUuid()), Command::prop(QUuid::createUuid(), true), Command::media(MediaItem("Gone", "/nothing.mov", MediaItem::Kind::Video)), b.sign("still here")});
        const auto look = b.live().look();
        QVERIFY(b.run(call(m))); QCOMPARE(b.signs(), QStringList("still here")); QCOMPARE(b.live().look(), look); QVERIFY(!b.live().media()); QCOMPARE(b.problems().size(), 4);
        b.run(call(m)); QCOMPARE(b.problems().size(), 4);
    }
    void everyKindHasWordsAndAStart()
    {
        using commands::Kind;
        Bench b; b.add(TimerSpec::Kind::countdown(1)); b.macro("M", {}); b.prop();
        StageLayoutSpec l; l.name = "L"; b.ws().stageLayouts.set({l});
        MediaPlaylist bin, dj; bin.name = "In"; bin.items = {MediaItem("Cam", "", MediaItem::Kind::Input)}; dj.name = "D"; dj.isAudio = true; dj.dj = DJRules(); b.ws().media.set({bin, dj});
        QList<Kind> offered;
        for (const auto &g : commands::groups()) offered += g.kinds;
        for (const auto k : commands::allKinds) {
            QVERIFY2(LiveTools::hasSymbol(commands::symbol(k)), qPrintable(commands::symbol(k)));
            QVERIFY(!commands::title(k).isEmpty());
            QCOMPARE(offered.count(k), k == Kind::Retired || k == Kind::ClearGroup ? 0 : 1);
            if (k == Kind::Retired) continue;
            const auto c = commands::make(k, *b.context);
            QVERIFY2(c, qPrintable(commands::title(k))); QCOMPARE(commands::kind(*c), k); QVERIFY(!commands::summary(*c, *b.context).contains("deleted")); QCOMPARE(Command::from(c->toJson()), c);
        }
    }
    void midiMessages()
    {
        for (const QList<int> &b : {QList<int>{0x90, 60, 100}, {0x8F, 0, 0}, {0xB2, 7, 127}, {0xC0, 5}}) QCOMPARE(MidiParts::from(b)->bytes(), b);
        QVERIFY(!MidiParts::from({0x90, 60})); QVERIFY(!MidiParts::from({0xF0, 1, 2})); QVERIFY(!MidiParts::from({0x90, 200, 1}));
        QCOMPARE((MidiParts{MidiParts::Kind::NoteOn, 99, 500, -5}.bytes()), QList<int>({0x9F, 127, 0}));
        QCOMPARE(MidiParts::noteName(60), "C4"); QCOMPARE(MidiParts::fromHex("F0 7E 7f"), QList<int>({0xF0, 0x7E, 0x7F})); QVERIFY(!MidiParts::fromHex("XY"));
    }

    // Clear groups and shortcuts
    void clearsItsLayersAndStopsTimelines()
    {
        Bench b; auto *d = b.context->documents()->create("Song", b.ws().libraries()[0]); const QString cue = d->sequence()[0].cue.id();
        QList<Command> stops;
        b.context->commands()->add([&](const Command &c) { if (c.kind != Command::Kind::Timeline) return false; stops.append(c); return true; });
        ClearGroupSpec g; g.name = "Words"; g.layers = {OutputLayer::Slide, OutputLayer::Timers}; g.stopsTimelines = true;
        b.ws().clearGroups.edit([&](auto &l) { l.append(g); });
        b.live().setMedia(LiveMedia(MediaItem("x", "/x", MediaItem::Kind::Image))); QVERIFY(b.context->commands()->show(cue, d));
        QVERIFY(b.run(Command::clearGroup(g.id))); QVERIFY(!b.live().slide()); QVERIFY(b.live().media()); QCOMPARE(stops, QList<Command>{Command::timeline(d->path(), false)});
        b.ws().clearGroups.editItem(g.id, [](auto &x) { x.stopsTimelines = false; }); b.context->commands()->show(cue, d); b.run(Command::clearGroup(g.id)); QCOMPARE(stops.size(), 1);
        b.run(Command::clearGroup(QUuid::createUuid())); QCOMPARE(b.problems().size(), 1); QVERIFY(b.live().media());
    }
    void shortcutsRunAndAreListed()
    {
        Bench b; auto *ui = b.context->ui(); auto *keys = new ShortcutCenter(b.tools.get()); Q_UNUSED(keys)
        const auto m = b.macro("Lights", {b.sign("on")}); const KeyShortcut k = "Ctrl+Shift+L";
        b.tools->settings->edit([&](auto &c) { c.macroShortcuts[m.id] = k; });
        QVERIFY(ui->trigger(k, false)); QCOMPARE(b.signs(), QStringList("on")); QVERIFY(!ui->trigger("Ctrl+L", false));
        QCOMPARE(ui->menuItems().size(), 1); QCOMPARE(ui->menuItems()[0].title, "Macro: Lights"); QCOMPARE(ui->menuItems()[0].menu, "Actions");
        QCOMPARE(ShortcutCenter::owner(*b.tools, k, ""), "Macro: Lights"); QCOMPARE(ShortcutCenter::owner(*b.tools, k, m.id), "");
        b.ws().macros.set({}); QVERIFY(ui->menuItems().isEmpty());
        ui->addMenu("File", "Open…", "Ctrl+O", [] {}); QCOMPARE(ShortcutCenter::owner(*b.tools, "Ctrl+O", ""), "Open…"); QCOMPARE(ShortcutCenter::owner(*b.tools, "Ctrl+Shift+O", ""), "");
    }

    // Storage
    void everythingComesBack()
    {
        QTemporaryDir root;
        LiveToolsConfig c; QUuid t; MacroSpec m;
        {
            Bench b(FakeClock(), root.path());
            t = b.add(Kind::until(36000), true, TimerFormat::Tenths);
            QList<Command> all;
            for (const auto k : commands::allKinds) if (const auto x = commands::make(k, *b.context)) all.append(*x);
            m = b.macro("All", all);
            c = b.tools->settings->config();
            c.macroShortcuts[m.id] = "Shift+F8"; c.macroCollections = {"B", "A"}; c.onePropAtATime = true; c.defaults.propAutoClear = 7;
            c.timerLook.slide = propArt::text("Look", ProSize(1920, 1080)).raw.encoded(); c.timerLook.transition = {Transition::Kind::Zoom, 1};
            b.tools->settings->set(c);
            b.ws().flush(); b.tools->settings->flush();
        }
        Bench again(FakeClock(), root.path());
        QCOMPARE(again.tools->settings->config(), c); QCOMPARE(again.ws().macros.items(), QList<MacroSpec>{m}); QCOMPARE(again.ws().timers.items()[0].id, t); QCOMPARE(again.tools->settings->style(t).format, TimerFormat::Tenths);
    }
    void acceptsOlderAndNewerFiles()
    {
        LiveToolsConfig c, d;
        QVERIFY(json::read(QJsonDocument::fromJson(R"({"onePropAtATime":true,"future":[1,2],"defaults":{"timerSeconds":60},"timerStyles":{"A":{"format":"from the future"}}})").object(), c));
        QCOMPARE(c.timerLook, TimerLook()); QVERIFY(c.onePropAtATime); QCOMPARE(c.defaults.timerSeconds, 60); QCOMPARE(c.defaults.propTransition.duration, 0.5); QCOMPARE(c.timerStyles["A"].format, TimerFormat::Automatic); QVERIFY(c.macroShortcuts.isEmpty());
        QVERIFY(json::read(QJsonDocument::fromJson(R"({"timerLook":{"slide":7},"messageOptions":{"a":{}},"stageNotes":[],"clearShortcuts":{}})").object(), d)); QCOMPARE(d, LiveToolsConfig());
    }

    // Lists
    void copiesMovesAndDeletes()
    {
        Bench b; auto &t = *b.tools; const auto x = b.macro("X", {}), y = b.macro("Y", {call(x)}), z = b.macro("Z", {});
        auto names = [&] { QStringList r; for (const auto &m : b.ws().macros.items()) r.append(m.name); return r; };
        t.move("macros", z.id, x.id); QCOMPARE(names(), QStringList({"Z", "X", "Y"})); t.move("macros", z.id, ""); QCOMPARE(names(), QStringList({"X", "Y", "Z"}));
        QCOMPARE(t.warning("macros", x.id), "Slides that use it will do nothing. 1 macro uses it and will skip that step. This cannot be undone.");
        t.duplicate("macros", x.id); QCOMPARE(names(), QStringList({"X", "X copy", "Y", "Z"})); t.setSectionName("macros"); QCOMPARE(t.name("macros", t.selected()), "X copy");
        t.remove("macros", x.id); QCOMPARE(names(), QStringList({"X copy", "Y", "Z"}));
        const auto timer = b.add(Kind::countdown(5)); TimerStyle s; s.format = TimerFormat::Seconds; t.settings->setStyle(s, timer); t.duplicate("timers", text(timer));
        QCOMPARE(b.ws().timers.items().size(), 2); QCOMPARE(t.settings->style(b.ws().timers.items()[1].id).format, TimerFormat::Seconds);
        QCOMPARE(t.warning("timers", text(timer)), "This cannot be undone.");
        const auto added = b.tools->addTimer(); QCOMPARE(added, b.ws().timers.items()[2].id); QCOMPARE(b.ws().timers.items()[2].name, "Timer");
    }
    void collections()
    {
        Bench b; auto &t = *b.tools; t.setSectionName("macros");
        for (const char *n : {"A", "B", "A"}) { auto m = b.macro(n, {}); b.ws().macros.editItem(m.id, [&](auto &x) { x.collection = n; }); }
        auto kinds = [&] { QStringList r; for (const auto &x : t.entryRows()->rows()) r.append(x.values[0].toString()[0] + x.values[1].toString()); return r; };
        QCOMPARE(kinds(), QStringList({"hA", "rA", "rA", "hB", "rB"}));
        t.raiseCollection("B"); QCOMPARE(kinds(), QStringList({"hB", "rB", "hA", "rA", "rA"}));
        t.renameCollection("A", "C"); QCOMPARE(t.macroCollections(), QStringList({"B", "C"})); t.renameCollection("C", "B"); QCOMPARE(t.macroCollections(), QStringList("B"));
        t.setMacroSearch("a"); QCOMPARE(t.macroRows()->count(), 2); t.setMacroSearch(""); QCOMPARE(t.macroRows()->count(), 3);
    }
};
AMVON_TEST(MacroTests)
#include "MacroTests.moc"
