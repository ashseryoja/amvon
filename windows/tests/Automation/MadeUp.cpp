#include "Desk.h"
#include <QDirIterator>
#include <cmath>

using namespace amvon;

/// Not a test: puts made-up timelines, events and settings into a workspace, to look at the pages. `AMVON_MADE_UP=<folder> AutomationTests MadeUp fill`,
/// and with such a workspace pictures of what the program does not open by itself: `AMVON_MADE_UP=… AMVON_PICTURES=<folder> AutomationTests MadeUp look`
class MadeUp : public QObject {
    Q_OBJECT
private slots:
    void fill()
    {
        const QString folder = qEnvironmentVariable("AMVON_MADE_UP");
        if (folder.isEmpty()) QSKIP("only on request");
        Stage s(folder);
        auto &ws = *s.workspace;
        QString song;
        QDirIterator it(folder + QStringLiteral("/Libraries"), {QStringLiteral("*.pro")}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) { const auto p = it.next(); const auto *x = s.c()->documents()->document(p); if (x && x->sequence().size() > 5 && (song.isEmpty() || p < song)) song = p; }
        auto *d = s.c()->documents()->document(song);
        QVERIFY(d);
        const auto &seq = d->sequence();
        const auto &macros = ws.macros.items();
        QVERIFY(seq.size() > 3 && macros.size() > 1);
        // A tone that comes and goes.
        QByteArray wav;
        const auto put = [&](quint32 v, int n) { for (int i = 0; i < n; ++i) wav.append(char(v >> (8 * i) & 255)); };
        const int rate = 11025, count = rate * 95;
        wav += "RIFF"; put(quint32(count * 2 + 36), 4); wav += "WAVEfmt "; put(16, 4); put(1, 2); put(1, 2); put(rate, 4); put(rate * 2, 4); put(2, 2); put(16, 2); wav += "data"; put(quint32(count * 2), 4);
        for (int i = 0; i < count; ++i) { const double t = double(i) / rate; put(quint16(qint16(32000 * std::sin(t * 1400) * (0.35 + 0.3 * std::sin(t * 0.7)) * (0.6 + 0.4 * std::sin(t * 9)))), 2); }
        const auto tone = folder + QStringLiteral("/Media/Rehearsal track.wav");
        QVERIFY(files::write(tone, wav));

        ActionRecorder recorder(s.c());
        TimelinePlayer player(s.c(), &recorder);
        player.open(song);
        player.edit(QStringLiteral("Fill"), [&](Timeline &t) {
            t.audio = MediaItem(QStringLiteral("Rehearsal track"), tone, MediaItem::Kind::Audio);
            t.audioLength = 95;
            t.followsTimecode = true;
            t.timecodeStart = 3600;
            t.cues.clear();
            const auto add = [&](double at, const Command &c) { TimelineCue q; q.time = at; q.command = c; t.cues.append(q); };
            const double times[] = {0, 12, 25, 41, 56, 80};
            for (int i = 0; i < 6 && i < seq.size(); ++i) add(times[i], Command::slide(song, seq[i].cue.id()));
            add(3, Command::macro(macros[0].id, macros[0].name));
            add(41, Command::look(ws.looks.items().first().id));
            add(84, Command::clearAll());
        });
        player.library.store.flush();

        Scheduler schedule(ws.settingsPath(QStringLiteral("schedule")), 300);
        const auto event = [&](const char *name, const ScheduledEvent::When &w, const std::optional<Command> &c) { ScheduledEvent e; e.name = QString::fromLatin1(name); e.when = w; e.command = c; return e; };
        const auto timer = ws.timers.items().value(0).id;
        schedule.store.set({event("Doors open", ScheduledEvent::When::weekly({1}, 9, 30), Command::macro(macros[0].id, macros[0].name)), event("", ScheduledEvent::When::weekly({2, 3, 4, 5, 6}, 18, 0, 30), Command::timer(timer, Command::TimerCommand::Start)), event("Rehearsal", ScheduledEvent::When::at({std::floor(wallSeconds() / 60) * 60 + 90000}), Command::slide(song, seq[0].cue.id())), event("", ScheduledEvent::When::at({std::floor(wallSeconds() / 3600) * 3600 + 200000}), {})});
        schedule.store.flush();

        AutomationSettings a;
        MidiMapping note, pedal, program;
        note.channel = 1; note.number = 60; note.command = Command::nextSlide();
        pedal.device = QStringLiteral("Pedal"); pedal.channel = 1; pedal.kind = MidiMessage::Kind::Control; pedal.number = 64; pedal.command = Command::clear(OutputLayer::Slide);
        program.kind = MidiMessage::Kind::Program; program.number = 4;
        a.midi.mappings = {note, pedal, program};
        a.osc.allowed = {QStringLiteral("127.0.0.1"), QStringLiteral("192.168.1.20")};
        a.network.place = QStringLiteral("lo0");
        Auth auth(a.access);
        auth.set(StoredSecret(QStringLiteral("TEST-2345"), true), Role::Control);
        auth.set(StoredSecret(QStringLiteral("VIEW-2345"), true), Role::View);
        auth.issue(Role::Control, QStringLiteral("iPhone"));
        auth.issue(Role::View, QStringLiteral("Lobby tablet"));
        a.access = auth.snapshot();
        Store<AutomationSettings> store(ws.settingsPath(QStringLiteral("automation")));
        store.set({a});
        store.flush();
        ws.flush();
    }
    void look()
    {
        const QString folder = qEnvironmentVariable("AMVON_PICTURES"), root = qEnvironmentVariable("AMVON_MADE_UP");
        if (folder.isEmpty()) QSKIP("only on request");
        Desk d(root);
        const auto save = [&](const char *name) { d.fade(); d.fade(); d.draw().save(folder + u'/' + QString::fromLatin1(name) + QStringLiteral(".png")); for (const auto &w : std::as_const(d.warnings)) qWarning("%s", qPrintable(w)); d.warnings.clear(); };
        for (const char *w : {"CalendarWindow", "TimelineWindow", "TimecodeWindow"}) { d.open(w); d.open(w, QSize(d.page->property("smallestWidth").toInt(), d.page->property("smallestHeight").toInt())); save(qPrintable(QStringLiteral("narrow-") + QString::fromLatin1(w))); }
        for (const char *w : {"NetworkSettings", "MidiSettings", "OscSettings"}) { d.open(w, {448, 700}); save(qPrintable(QStringLiteral("narrow-") + QString::fromLatin1(w))); }
        d.open("CalendarWindow", {984, 632});
        d.click(QStringLiteral("Action"));
        save("picker");
        d.type(QStringLiteral("timer"));
        save("picker-search");
        d.key(Qt::Key_Escape);
        d.fade();
        d.click(QStringLiteral("Action"));
        d.fade();
        d.click(QStringLiteral("Text and MIDI"));
        save("picker-midi");
        d.open("TimelineWindow", {984, 632});
        d.click(QStringLiteral("Choose whose timeline to open"));
        save("presentations");
        d.key(Qt::Key_Escape);
        d.fade();
        d.click(QStringLiteral("Sound that plays with this timeline"));
        save("sound");
    }
};
AMVON_TEST(MadeUp)
#include "MadeUp.moc"
