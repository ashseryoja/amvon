#include "Automation/Commands/CommandText.h"
#include "Automation/Commands/RemoteActions.h"
#include "Automation/Network/Catalog.h"
#include "Automation/Timeline/CueChoice.h"
#include "Automation/Timeline/StripMath.h"
#include "Automation/Timeline/SoundLook.h"
#include "Automation/Timeline/Timeline.h"
#include "Stage.h"
#include <cmath>

using namespace amvon;

namespace {
/// A timeline of a sample presentation, with time moved by hand.
struct Show : Stage {
    PresentationDocument *document = sample();
    std::unique_ptr<ActionRecorder> recorder = std::make_unique<ActionRecorder>(c());
    std::unique_ptr<TimelinePlayer> player = std::make_unique<TimelinePlayer>(c(), recorder.get());
    double time = 1000;
    QList<Command> ran;
    Show()
    {
        player->usesTimer = false;
        player->now = [this] { return time; };
        QObject::connect(c()->commands(), &CommandCenter::performed, player.get(), [this](const Command &x) { ran.append(x); });
        player->open(document->path());
    }
    void pass(double s, double step = 0.02) { for (double left = s; left > 1e-9;) { const double d = std::min(step, left); time += d; left -= d; player->tick(); } }
    QString cueID(int i) const { return document->sequence()[i].cue.id(); }
    Command slide(int i) const { return Command::slide(document->path(), cueID(i)); }
    void fill(const QList<std::pair<double, Command>> &cues) { player->edit(QStringLiteral("Fill"), [&](Timeline &t) { t.cues.clear(); for (const auto &[at, x] : cues) { TimelineCue q; q.time = at; q.command = x; t.cues.append(q); } }); }
    const QList<TimelineCue> &cues() const { return player->timeline()->cues; }
    static QList<Command> signs(const QStringList &names) { QList<Command> l; for (const auto &n : names) l.append(sign(n)); return l; }
};
bool about(double a, double b, double by = 0.001) { return std::abs(a - b) < by; }
}

class TimelineTests : public QObject {
    Q_OBJECT
private slots:
    void runsCuesOnceAndInOrder()
    {
        Show s; s.fill({{2, sign("b")}, {0, sign("a")}, {2.01, sign("c")}}); auto &p = *s.player;
        p.play(); s.pass(1); QCOMPARE(s.ran, Show::signs({"a"})); s.pass(0.99); QCOMPARE(s.ran.size(), 1); s.pass(0.5); QCOMPARE(s.ran, Show::signs({"a", "b", "c"})); s.pass(5); QCOMPARE(s.ran.size(), 3); QVERIFY(!p.isPlaying()); QVERIFY(about(p.position(), 4.01));
        p.play(); s.pass(0.1); QCOMPARE(s.ran.size(), 4); // from the beginning again
    }
    void pausesSeeksAndLoops()
    {
        Show s; s.fill({{1, sign("a")}, {3, sign("b")}}); auto &p = *s.player; p.edit("Length", [](Timeline &t) { t.length = 4; });
        p.play(); s.pass(0.5); p.pause(); s.time += 100; p.tick(); QVERIFY(s.ran.isEmpty()); QVERIFY(about(p.position(), 0.5)); p.play(); p.seek(2); QVERIFY(s.ran.isEmpty()); s.pass(1.5); QCOMPARE(s.ran, Show::signs({"b"}));
        p.edit("Loop", [](Timeline &t) { t.loops = true; }); s.pass(4); QVERIFY(p.isPlaying()); QCOMPARE(s.ran, Show::signs({"b", "a", "b"})); p.seek(-5); QCOMPARE(p.position(), 0.0); p.seek(99); QCOMPARE(p.position(), 4.0);
    }
    void startingInTheMiddleShowsTheSlideThatBelongsThere()
    {
        Show s; s.fill({{0, s.slide(0)}, {5, s.slide(1)}, {10, s.slide(2)}, {10, sign("x")}}); auto *live = s.live();
        s.player->seek(7); QVERIFY(!live->slide()); s.player->play(); QCOMPARE(live->slideIndex(), 1); QVERIFY(live->props().isEmpty()); s.pass(3.1); QCOMPARE(live->slideIndex(), 2); QVERIFY(live->props().contains(signID("x")));
    }
    void recordsWhatTheUserDidAndNothingElse()
    {
        Show s; auto *c = s.c(); auto &p = *s.player; MacroSpec m; m.name = "M"; m.commands = {sign("inner"), Command::clear(OutputLayer::Media)}; c->workspace()->macros.set({m});
        p.setRecording(true); p.play(); s.pass(1); c->commands()->run(Command::nextSlide()); s.recorder->flush(); s.pass(1); c->commands()->run(Command::macro(m.id, "M")); s.recorder->flush(); s.pass(1); c->commands()->show(s.cueID(2), s.document, 2); QVERIFY(until([&] { return s.cues().size() == 3; }));
        const QList<Command> wanted{s.slide(0), Command::macro(m.id, "M"), s.slide(2)}; for (int i = 0; i < 3; ++i) { QCOMPARE(s.cues()[i].command, wanted[i]); QVERIFY(about(s.cues()[i].time, i + 1, 0.03)); } QCOMPARE(s.cues()[0].position, 0); QVERIFY(!s.cues()[1].position); QCOMPARE(s.cues()[2].position, 2);
        p.setRecording(false); p.seek(0); s.pass(3.5); s.recorder->flush(); QCOMPARE(s.cues().size(), 3); // playing back records nothing
        p.undo.undoLists(); QCOMPARE(s.cues().size(), 2); QVERIFY(p.undo.canRedo()); p.undo.redo(); QCOMPARE(s.cues().size(), 3);
    }
    void goesPastTheEndToAddSomethingThere()
    {
        Show s; auto &p = *s.player; QCOMPARE(p.timeline()->reach(), 10.0); p.seek(8); QCOMPARE(p.position(), 8.0); p.add(sign("a"), p.position()); QCOMPARE(p.timeline()->end(), 10.0); p.seek(500); QCOMPARE(p.position(), p.timeline()->reach()); QVERIFY(p.position() > 12);
        p.play(); QCOMPARE(p.position(), 0.0); p.seek(500); QCOMPARE(p.position(), 10.0); s.pass(0.1); QVERIFY(!p.isPlaying()); // while it plays, no further than the end
        p.setRecording(true); p.play(); s.pass(30, 0.5); QVERIFY(p.position() > 25); QVERIFY(p.span() > p.position()); p.pause(); p.setRecording(false); p.seek(0); QCOMPARE(p.span(), p.timeline()->reach());
    }
    void takesOverWhatABackupHolds()
    {
        Show s; auto &p = *s.player; s.fill({{1, sign("a")}, {2, sign("b")}}); const auto kept = QJsonDocument(json::write(p.library.store.items()).toArray()).toJson(); QSet<QUuid> all; for (const auto &c : s.cues()) all.insert(c.id);
        p.remove(all); p.play(); QVERIFY(s.cues().isEmpty()); QCOMPARE(s.c()->ui()->notices()->current().value("text").toString(), "Deleted 2 cues."); s.c()->ui()->notices()->dismiss();
        QVERIFY(p.library.store.replace(kept)); QCOMPARE(s.cues().size(), 2); QVERIFY(!p.isPlaying() && !p.undo.canUndo()); p.edit("Loop", [](Timeline &t) { t.loops = true; }); QCOMPARE(p.library.store.items().size(), 1); QCOMPARE(p.library.store.items()[0].cues.size(), 2); // nothing of the old one is written back
        const auto path = p.timeline()->path; QVERIFY(p.library.store.replace("[]")); QVERIFY(s.cues().isEmpty()); QCOMPARE(p.timeline()->path, path);
    }
    void numbersFollowTheOrderInUse()
    {
        Show s; auto *c = s.c(); const auto first = s.cueID(0); s.document->edit("Order", [&](ProPresentation &x) {
            ProGroup refrain(QStringLiteral("Refrain"), ProColor{1, 0, 0}); auto ids = x.groups[0].cueIDs(); refrain.setCueIDs({ids.takeLast()}); x.groups[0].setCueIDs(ids); x.groups.append(refrain);
            x.arrangements = {ProArrangement(QStringLiteral("Refrain first"), {refrain.id(), x.groups[0].id()})};
        });
        const CommandText words(c); const auto slide = Command::slide(s.document->path(), first); QCOMPARE(words.title(slide), QStringLiteral("Show “Sample”, slide 1")); s.document->setArrangement(s.document->content().arrangements[0].id()); QCOMPARE(words.title(slide), QStringLiteral("Show “Sample”, slide 2"));
        Catalog catalog(c); RemoteActions api(c, &catalog); api.run({{"action", "slideNumber"}, {"number", 2}}); QVERIFY(c->live()->slide()); QCOMPARE(c->live()->slide()->cueID, first); QCOMPARE(c->live()->slideIndex(), 1);
    }
    void choosingCues()
    {
        QList<QUuid> a; for (int i = 0; i < 5; ++i) a.append(QUuid::createUuid()); const auto some = [&](std::initializer_list<int> l) { QSet<QUuid> s; for (const int i : l) s.insert(a[i]); return s; };
        CueChoice c; c.step(1, false, a); QCOMPARE(c.ids(), some({0})); c.clear(); c.step(-1, false, a); QCOMPARE(c.ids(), some({4})); c.choose(a[1]); c.extend(a[3], a); QCOMPARE(c.ids(), some({1, 2, 3})); c.extend(a[0], a); QCOMPARE(c.ids(), some({0, 1})); // the range turns around where it began
        c.toggle(a[4]); QCOMPARE(c.ids(), some({0, 1, 4})); c.toggle(a[0]); QCOMPARE(c.count(), 2); c.chooseAll(a); QCOMPARE(c.count(), 5); c.step(1, false, a); QCOMPARE(c.ids(), some({4})); c.step(-1, true, a); QCOMPARE(c.ids(), some({3, 4})); c.keep({a[4]}); QCOMPARE(c.ids(), some({4})); QVERIFY(!c.shown());
    }
    void theStripFollowsAndZoomsAroundItsMiddle()
    {
        QVERIFY(!strip::following(900, 895, 0, 800)); QCOMPARE(strip::following(801, 799, 0, 800).value(), 721.0); QCOMPARE(strip::following(2000, std::nullopt, 0, 800).value(), 1920.0); QCOMPARE(strip::following(5, std::nullopt, 700, 800).value(), 0.0); // scrolled away to somewhere else: stays
        QCOMPARE(strip::keepingMiddle(100, 200, 10, 20), 300.0); QCOMPARE(strip::keepingMiddle(0, 200, 20, 10), 0.0); QCOMPARE(strip::zoomed(10, 2, 8), 20.0); QCOMPARE(strip::zoomed(10, 0.5, 8), 0.0); QCOMPARE(strip::zoomed(300, 2, 8), strip::largest);
    }
    void separatesASlideFromItsOwnActions()
    {
        using E = ActionRecorder::Event; using A = ActionRecorder::Action; const QString path = "/a.pro"; const auto cue = ProCue::blank({1920, 1080}); const auto look = Command::look(QUuid("00000000-0000-0000-0000-000000000001")); const auto media = [] { return Command::media(MediaItem("V", "/v.mov", MediaItem::Kind::Video)); };
        const auto ran = [](const Command &c) { return E{c, {}, {}, {}}; }; const E shown{{}, path, cue, 4}; const A slide{Command::slide(path, cue.id()), 4};
        const auto roots = [&](const QList<E> &e) { return ActionRecorder::actions(e, [&](const QString &id, const QString &) { return id == "ID" ? QList{look} : id == "Outer" ? QList{Command::nextSlide(), Command::clearAll()} : QList<Command>(); }, [&](const ProCue &) { return QList{media(), Command::macro("id", "")}; }); };
        const QList<E> own{ran(Command::macro("ID", "Lights")), ran(look), ran(media()), shown}; const auto item = media();
        QCOMPARE(roots(own), QList{slide}); QCOMPARE(roots(QList{ran(Command::nextSlide())} + own), QList{slide}); QCOMPARE(roots({ran(item)}), (QList{A{item, {}}})); QVERIFY(roots({ran(Command::nextSlide())}).isEmpty());
        QCOMPARE(roots(QList{ran(Command::macro("Outer", "")), ran(Command::nextSlide())} + own + QList{ran(Command::clearAll()), ran(sign("x"))}), (QList{A{Command::macro("Outer", ""), {}}, A{sign("x"), {}}}));
    }
    /// Through the real command centre, with a slide that also clears a layer and starts a timer.
    void recordsOnlyTheSlideNotWhatItStarts()
    {
        Show s; auto *c = s.c(); TimerSpec timer; timer.name = "Talk"; timer.kind = TimerSpec::Kind::countdown(60); c->workspace()->timers.set({timer}); const auto start = Command::timer(timer.id, Command::TimerCommand::Start), stop = Command::timer(timer.id, Command::TimerCommand::Stop), clear = Command::clear(OutputLayer::Props);
        s.document->edit("Actions", [&](ProPresentation &p) { for (auto &q : p.cues) if (q.id() == s.cueID(1)) { auto a = q.actions(); for (const auto &k : {start, clear}) a.append(actions::action(k, *c->workspace()).value()); q.setActions(a); } });
        s.player->setRecording(true); c->commands()->run(s.slide(1)); QVERIFY(s.ran.contains(start) && s.ran.contains(clear)); QVERIFY(until([&] { return !s.cues().isEmpty(); })); c->commands()->run(stop); QVERIFY(until([&] { return s.cues().size() == 2; })); QCOMPARE(s.cues()[0].command, s.slide(1)); QCOMPARE(s.cues()[1].command, stop);
    }
    void soundLeadsTheTime()
    {
        Show s; Deck deck; auto *c = s.c(); auto *live = s.live(); c->playback = &deck; const MediaItem song("Song", "/song.mp3", MediaItem::Kind::Audio); auto &p = *s.player;
        p.edit("Sound", [&](Timeline &t) { t.audio = song; t.audioLength = 60; TimelineCue q; q.time = 10; q.command = sign("x"); t.cues = {q}; });
        c->commands()->add([live](const Command &x) { if (x.kind != Command::Kind::Audio) return false; auto m = *x.item; m.inPoint = 0; live->setAudio(LiveMedia{m}); return true; }); // the bin has its own settings for this file
        p.seek(9); p.play(); QCOMPARE(live->audio()->item.inPoint, 9.0); QVERIFY(live->audio()->item.playback == PlaybackMode::Stop); deck.status->position = 9.4; s.pass(0.02); QVERIFY(about(p.position(), 9.4)); deck.status->position = 10.1; s.pass(0.7, 0.7); QVERIFY(live->props().contains(signID("x"))); p.pause(); QVERIFY(!live->audio()); c->playback = nullptr;
    }
    void answersCommandsAndClearing()
    {
        Show s; auto *c = s.c(); auto *run = c->commands(); auto &p = *s.player; run->add([&](const Command &x) { return x.kind == Command::Kind::Timeline && p.handle(x.text, x.on); }); const auto on = Command::timeline(s.document->path(), true), off = Command::timeline(s.document->path(), false);
        QVERIFY(!run->run(on)); s.fill({{0, Command::clearAll()}, {9, Command::nextSlide()}}); QVERIFY(run->run(on)); s.pass(1); QVERIFY(p.isPlaying()); // its own Clear does not stop it
        QVERIFY(run->run(off)); QVERIFY(!p.isPlaying()); p.play(); run->run(Command::clearAll()); QVERIFY(!p.isPlaying());
        ClearGroupSpec g; g.name = "Text"; g.stopsTimelines = false; c->workspace()->clearGroups.set({g}); p.play(); run->run(Command::clearGroup(g.id)); QVERIFY(p.isPlaying()); c->workspace()->clearGroups.editItem(g.id, [](auto &x) { x.stopsTimelines = true; }); run->run(Command::clearGroup(g.id)); QVERIFY(!p.isPlaying());
    }
    void aCueMayOpenAnotherTimeline()
    {
        Show s; auto &p = *s.player; s.c()->commands()->add([&](const Command &x) { return x.kind == Command::Kind::Timeline && p.handle(x.text, x.on); }); const auto first = s.document->path(); auto *other = s.sample({"One", "Two"}, "Other");
        p.open(other->path()); s.fill({{0, sign("other")}, {30, sign("end")}}); p.open(first); s.fill({{1, Command::timeline(other->path(), true)}}); p.edit("Length", [](Timeline &t) { t.length = 1; }); p.play(); s.pass(1.5); QVERIFY(p.isPlaying()); QCOMPARE(p.document(), other); s.pass(1); QVERIFY(s.live()->props().contains(signID("other")));
    }
    void staysWithARenamedPresentation()
    {
        Show s; auto *c = s.c(); const auto before = files::read(s.document->path()); s.fill({{0, s.slide(1)}}); s.player->library.store.flush(); QCOMPARE(files::read(s.document->path()), before); QCOMPARE(s.player->timeline()->path, "Libraries/" + QFileInfo(QFileInfo(s.document->path()).path()).fileName() + "/Sample.pro");
        const auto old = s.document->path(), now = QFileInfo(old).path() + "/Renamed.pro"; c->documents()->close(old); QVERIFY(QFile::rename(old, now)); ActionRecorder r(c); TimelinePlayer p(c, &r); double time = 5; p.usesTimer = false; p.now = [&] { return time; }; p.open(now); QCOMPARE(p.timeline()->cues.size(), 1); p.play(); time += 1; p.tick(); QVERIFY(s.live()->slideDocument().endsWith("/Renamed.pro")); QCOMPARE(s.live()->slideIndex(), 1);
    }
    void followsTimecode()
    {
        Show s; s.fill({{1, sign("a")}, {5, sign("b")}}); auto &p = *s.player; p.edit("Follow", [](Timeline &t) { t.followsTimecode = true; t.timecodeStart = 3600; }); p.follow(100); QVERIFY(!p.isPlaying());
        double t = 3600; const auto run = [&](double n) { for (int i = 0; i < int(n * 25); ++i) { t += 0.04; s.time += 0.04; p.follow(t); p.tick(); } };
        run(2); QVERIFY(p.isFollowing()); QVERIFY(about(p.position(), 2, 0.06)); QCOMPARE(s.ran, Show::signs({"a"})); t = 3604.5; run(1); QCOMPARE(s.ran, Show::signs({"a", "b"})); p.follow({}); QVERIFY(!p.isPlaying());
        p.open(s.sample({"x"}, "Other")->path()); p.follow(3601); QCOMPARE(p.timeline()->cues.size(), 2); QVERIFY(p.isFollowing()); // finds the timeline this time belongs to
    }
    void playsByItselfWithItsOwnTimer()
    {
        Show s; s.fill({{0.05, sign("a")}}); auto &p = *s.player; p.edit("Length", [](Timeline &t) { t.length = 0.15; }); p.usesTimer = true; p.now = &steadySeconds; p.play(); QVERIFY(until([&] { return !p.isPlaying(); }, 1500)); QCOMPARE(s.ran, Show::signs({"a"})); QCOMPARE(p.position(), 0.15);
    }
    void hasTheFormOfTheMac()
    {
        Timeline t; t.path = "Libraries/Default/A.pro"; t.presentationID = "P"; t.timecodeStart = 3600; TimelineCue c; c.time = 1.5; c.command = Command::nextSlide(); t.cues = {c};
        const QJsonObject o{{"id", text(t.id)}, {"path", t.path}, {"presentationID", "P"}, {"cues", QJsonArray{QJsonObject{{"id", text(c.id)}, {"time", 1.5}, {"command", QJsonObject{{"nextSlide", QJsonObject()}}}}}}, {"loops", false}, {"followsTimecode", false}, {"timecodeStart", 3600.0}}; QCOMPARE(json::write(t).toObject(), o); Timeline back; QVERIFY(json::read(QJsonValue(o), back)); QCOMPARE(back, t); QCOMPARE(t.end(), 3.5);
    }
    void looksAtSound()
    {
        // Half a second of silence, then half a second of a tone: 16 bit, one channel.
        Stage s; QByteArray d; const auto put = [&](quint32 v, int n) { for (int i = 0; i < n; ++i) d.append(char(v >> (8 * i) & 255)); }; d += "RIFF"; put(88200 + 36, 4); d += "WAVEfmt "; put(16, 4); put(1, 2); put(1, 2); put(44100, 4); put(88200, 4); put(2, 2); put(16, 2); d += "data"; put(88200, 4); for (int i = 0; i < 44100; ++i) put(quint32(quint16(qint16(i < 22050 ? 0 : 9000 * std::sin(i * 0.3)))), 2);
        const auto path = s.workspace->root + "/tone.wav"; QVERIFY(files::write(path, d)); std::optional<SoundLook> got; bool done = false; auto hold = SoundLook::read(path, s.c(), [&](const auto &l) { got = l; done = true; }); QVERIFY(until([&] { return done; })); QVERIFY(got); QVERIFY2(about(got->seconds, 1, 0.01), qPrintable(QString::number(got->seconds))); const auto n = got->peaks.size(); QVERIFY(n > 100); QCOMPARE(got->peaks[n / 4], 0.f); QVERIFY(got->peaks[n * 3 / 4] > 0.95f);
        done = false; hold = SoundLook::read(s.workspace->root + "/none.wav", s.c(), [&](const auto &l) { got = l; done = true; }); QVERIFY(until([&] { return done; })); QVERIFY(!got); hold = SoundLook::read(path, s.c(), [&](const auto &) { QFAIL("nobody asks any more"); }); hold.reset(); QTest::qWait(60); QCOMPARE(SoundLook::fold({1, 2, 4}, 10), (QList<float>{0.25f, 0.5f, 1.f}));
    }
    void namesEveryCommandInPlainWords()
    {
        Stage s; auto *c = s.c(); auto *d = s.sample(); const CommandText t(c); TimerSpec timer; timer.name = "Break"; c->workspace()->timers.set({timer}); const auto start = Command::timer(timer.id, Command::TimerCommand::Start), slide = Command::slide(d->path(), d->sequence()[1].cue.id()); const MediaItem a("A", "/a", MediaItem::Kind::Image); const auto none = QUuid::createUuid();
        const QList<Command> all{Command::clear(OutputLayer::VideoInput), Command::clearAll(), Command::clearGroup(none), Command::look(c->workspace()->looks.items()[0].id), Command::stageLayout(none, none), Command::macro("x", ""), start, Command::showTimer(timer.id, true), Command::adjustTimer(timer.id, -30), Command::prop(none, true), Command::media(a), Command::audio(a), Command::videoInput(none), slide, Command::nextSlide(), Command::previousSlide(), Command::timeline(d->path(), true), Command::record(true), Command::midi({0x90, 60, 100}), Command::playlist(none, Command::PlaylistCommand::Press)};
        const QRegularExpression id("[0-9A-F]{8}-"); for (const auto &x : all) { const auto w = t.title(x); QVERIFY(!w.isEmpty() && w[0].isUpper()); QVERIFY2(!w.contains(id), qPrintable(w)); QVERIFY2(QFile::exists(":/amvon/symbols/" + CommandText::symbol(x) + ".svg"), qPrintable(CommandText::symbol(x))); }
        QCOMPARE(t.title(start), QStringLiteral("Start timer “Break”")); QCOMPARE(t.title(slide), QStringLiteral("Show “Sample”, slide 2")); QCOMPARE(t.title(Command::adjustTimer(timer.id, -30)), QStringLiteral("Take 30 s from timer “Break”")); QCOMPARE(t.title(Command::macro("x", "")), "Run macro that no longer exists"); QCOMPARE(t.title(Command::midi({0x90, 60, 100})), "Send MIDI: note C4 (60), velocity 100, channel 1"); for (const auto &x : t.sections()) QVERIFY(!x.commands.isEmpty());
    }
};
AMVON_TEST(TimelineTests)
#include "TimelineTests.moc"
