#include "Automation/Interface/ActionList.h"
#include "Automation/Interface/DateWords.h"
#include "Automation/Interface/QrCode.h"
#include "Automation/Interface/SettingsPages.h"
#include "Desk.h"
#include <QCryptographicHash>
#include <QImage>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUdpSocket>

using namespace amvon;
using Kind = NetworkServer::State::Kind;

namespace {
QString kept(const Stage &s) { QFile f(s.workspace->settingsPath(QStringLiteral("automation"))); return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString(); }
QDateTime at(int y, int m, int d, int h, int min, int s = 0) { return {QDate(y, m, d), QTime(h, min, s)}; }
}

/// The module as a whole: settings, the server, OSC, MIDI and timelines, and the words of its pages.
class ModelTests : public QObject {
    Q_OBJECT
private slots:
    void startsQuietAndKeepsSettings()
    {
        Stage s;
        QString code;
        {
            AutomationModel m(s.c());
            QCOMPARE(m.serverState().kind, Kind::Stopped); QVERIFY(!m.settings().midi.isOn); QVERIFY(!m.settings().osc.isOn); QVERIFY(!m.settings().access.control);
            m.change([](auto &a) { a.network.place = QStringLiteral("lo0"); a.network.port = 0; a.network.isOn = true; });
            QVERIFY(until([&] { return m.serverState().kind == Kind::Running; }));
            QVERIFY(until([&] { return m.settings().access.control.has_value() && !m.isMaking(Role::Control); })); // the first code is made by itself
            code = m.code(Role::Control);
            QCOMPARE(code.size(), 9);
            QVERIFY(!m.addresses().isEmpty()); for (const auto &a : m.addresses()) QVERIFY2(a.startsWith(QStringLiteral("http://127.0.0.1:")), qPrintable(a));
            QTcpSocket socket; socket.connectToHost(QHostAddress::LocalHost, m.serverState().port); QVERIFY(until([&] { return socket.state() == QAbstractSocket::ConnectedState; }));
            m.change([](auto &a) { a.network.isOn = false; });
            QVERIFY(until([&] { return m.serverState().kind == Kind::Stopped; }));
            m.finish();
        }
        QVERIFY(kept(s).contains(QStringLiteral("lo0"))); QVERIFY(!kept(s).contains(code)); // only what is made of it is on disk
        AutomationModel again(s.c());
        QCOMPARE(again.settings().network.place, QStringLiteral("lo0")); QVERIFY(again.code(Role::Control).isEmpty()); QVERIFY(again.settings().access.control.has_value());
        again.finish();
    }
    void saysWhyTheServerCannotStart()
    {
        Stage s; AutomationModel m(s.c());
        QTcpServer other; QVERIFY(other.listen(QHostAddress::LocalHost, 0));
        m.change([&](auto &a) { a.network.place = QStringLiteral("lo0"); a.network.port = other.serverPort(); a.network.isOn = true; });
        QVERIFY(until([&] { return m.serverState().kind == Kind::Failed; }));
        QVERIFY2(m.serverState().problem.contains(QString::number(other.serverPort())), qPrintable(m.serverState().problem));
        other.close(); m.change([](auto &a) { a.network.port = 0; }); // another port, and it runs
        QVERIFY(until([&] { return m.serverState().kind == Kind::Running; }));
        m.finish();
    }
    /// A cable that is pulled out: the server waits for the network it was told to use, and comes back with it.
    void waitsForItsNetwork()
    {
        Stage s; AutomationModel m(s.c());
        const NetworkPlace own{QStringLiteral("lo0"), QStringLiteral("This computer"), QStringLiteral("127.0.0.1")}, cable{QStringLiteral("cable"), QStringLiteral("Ethernet"), QStringLiteral("127.0.0.1")};
        QList<NetworkPlace> there{own};
        m.findPlaces = [&] { return there; };
        m.change([](auto &a) { a.network.place = QStringLiteral("cable"); a.network.port = 0; a.network.isOn = true; });
        m.checkPlaces();
        QVERIFY(until([&] { return m.serverState().kind == Kind::Failed; })); QVERIFY(!m.serverState().problem.isEmpty());
        there = {cable, own}; m.checkPlaces();
        QVERIFY(until([&] { return m.serverState().kind == Kind::Running; }));
        there = {own}; m.checkPlaces();
        QVERIFY(until([&] { return m.serverState().kind == Kind::Failed; }));
        m.finish();
    }
    void codesAndPasswords()
    {
        Stage s; AutomationModel m(s.c());
        m.newCode(Role::View); QVERIFY(until([&] { return m.settings().access.view.has_value() && !m.isMaking(Role::View); }));
        const auto first = m.code(Role::View); QCOMPARE(first.size(), 9);
        m.newCode(Role::View); QVERIFY(until([&] { return !m.isMaking(Role::View); })); QVERIFY(m.code(Role::View) != first);
        m.setPassword(QStringLiteral("long enough"), Role::View); QVERIFY(until([&] { return !m.isMaking(Role::View); })); QVERIFY(m.code(Role::View).isEmpty()); QVERIFY(!m.settings().access.view->isCode);
        m.newCode(Role::View); m.turnOff(Role::View); // changed their mind while it was being made
        QTest::qWait(50); QVERIFY(until([&] { return !m.isMaking(Role::View); })); QVERIFY(!m.settings().access.view); QVERIFY(m.code(Role::View).isEmpty());
        m.finish();
    }
    void carriesOutWhatComesThroughOsc()
    {
        Stage s; s.sample(); AutomationModel m(s.c());
        quint16 port = 0; { QUdpSocket free; QVERIFY(free.bind(QHostAddress::LocalHost, 0)); port = free.localPort(); }
        m.change([&](auto &a) { a.osc.interface_ = QStringLiteral("lo0"); a.osc.port = port; a.osc.allowed = {QStringLiteral("127.0.0.1")}; a.osc.isOn = true; });
        QUdpSocket out;
        const auto send = [&](const QByteArray &address) { QByteArray d = address; d.append('\0'); while (d.size() % 4) d.append('\0'); d += QByteArray(",\0\0\0", 4); out.writeDatagram(d, QHostAddress::LocalHost, port); };
        QVERIFY(until([&] { send("/amvon/next"); QTest::qWait(10); return s.live()->slide().has_value(); }));
        send("/amvon/nothing/like/this"); QVERIFY(until([&] { return !m.lastOscProblem().isEmpty(); }));
        send("/amvon/next"); QVERIFY(until([&] { return m.lastOscProblem().isEmpty(); })); // the last one worked
        m.finish();
    }
    void sendsMidiAndRunsTimelinesAsCommands()
    {
        Stage s; auto *d = s.sample(); AutomationModel m(s.c());
        QVERIFY(!s.c()->commands()->run(Command::midi(QList<int>{0x90, 0x3c, 0x64}))); // MIDI is off
        QVERIFY(!s.c()->commands()->run(Command::timeline(d->path(), true))); // has none
        m.player.open(d->path()); m.player.edit(QStringLiteral("Fill"), [&](Timeline &t) { TimelineCue c; c.command = Command::slide(d->path(), d->sequence()[1].cue.id()); t.cues = {c}; t.length = 60; });
        QVERIFY(s.c()->commands()->run(Command::timeline(d->path(), true))); QVERIFY(m.player.isPlaying());
        QVERIFY(until([&] { return s.live()->slide().has_value(); }));
        QVERIFY(s.c()->commands()->run(Command::timeline(d->path(), false))); QVERIFY(!m.player.isPlaying());
        m.finish();
    }
    void whatTheFirewallOfWindowsMeans()
    {
        using Rule = FirewallState::Rule;
        FirewallState f; QVERIFY(firewallWords(f, true, false).text.isEmpty()); // not Windows, or it would not say
        f.rule = Rule::NotAsked; const auto before = firewallWords(f, false, false); QVERIFY(before.text.contains(QStringLiteral("Windows will ask"))); QVERIFY(before.text.contains(QStringLiteral("Choose Allow"))); QCOMPARE(before.tone, QStringLiteral("off")); QVERIFY(before.action.isEmpty());
        f.isPublic = true; QVERIFY(firewallWords(f, false, false).text.contains(QStringLiteral("public"))); QCOMPARE(firewallWords(f, false, false).action, QStringLiteral("Network settings…"));
        QCOMPARE(firewallWords(f, true, false).tone, QStringLiteral("busy"));
        f = {Rule::Blocked, false, false}; QCOMPARE(firewallWords(f, true, false).tone, QStringLiteral("problem")); QCOMPARE(firewallWords(f, true, false).action, QStringLiteral("Firewall settings…"));
        f = {Rule::Allowed, false, true}; QVERIFY(firewallWords(f, true, false).text.isEmpty());
        f = {Rule::Allowed, true, false}; QCOMPARE(firewallWords(f, true, false).action, QStringLiteral("Network settings…"));
        f = {Rule::Blocked, true, false}; QVERIFY(firewallWords(f, true, true).text.isEmpty()); // this computer reaches itself
    }

    // MARK: Words

    void datesInTheOrderOfThisComputer()
    {
        const auto here = DateWords::of(QLocale(QLocale::German, QLocale::Germany)), us = DateWords::of(QLocale(QLocale::English, QLocale::UnitedStates)), iso = DateWords::of(QLocale(QLocale::Chinese, QLocale::China));
        const auto t = at(2026, 6, 5, 21, 4, 9);
        QCOMPARE(here.write(t, true), QStringLiteral("05.06.2026 21:04:09")); QCOMPARE(us.write(t, true), QStringLiteral("06/05/2026 09:04:09 PM")); QCOMPARE(iso.write(t, true), QStringLiteral("2026/06/05 21:04:09"));
        QCOMPARE(here.write(t, false), QStringLiteral("21:04:09")); QCOMPARE(here.firstDay, 2); QCOMPARE(us.firstDay, 1);
        QCOMPARE(here.moment(at(2026, 6, 5, 9, 30)), QStringLiteral("5 Jun 2026 at 09:30")); QCOMPARE(here.coming(t, {2026, 6, 5}), QStringLiteral("Today, 21:04")); QCOMPARE(here.coming(t, {2026, 6, 4}), QStringLiteral("Tomorrow, 21:04")); QCOMPARE(here.coming(at(2026, 6, 8, 10, 0), {2026, 6, 4}), QStringLiteral("Mon, 8 Jun, 10:00"));
    }
    void readsWhatPeopleType()
    {
        const auto here = DateWords::of(QLocale(QLocale::German, QLocale::Germany)), us = DateWords::of(QLocale(QLocale::English, QLocale::UnitedStates));
        const auto base = at(2026, 6, 5, 21, 4, 9);
        for (const auto &w : {here, us}) { QCOMPARE(w.read(w.write(base, true), base, true), base); QCOMPARE(w.read(w.write(base, false), at(2026, 6, 5, 1, 1), false), base); }
        QCOMPARE(here.read(QStringLiteral("7.8.2027 9:05"), base, true), at(2027, 8, 7, 9, 5)); QCOMPARE(us.read(QStringLiteral("8/7/2027 9:05 am"), base, true), at(2027, 8, 7, 9, 5));
        QCOMPARE(here.read(QStringLiteral("18:30"), base, false), at(2026, 6, 5, 18, 30));
        for (const char *bad : {"", "nonsense", "31.02.2026 10:00", "25:00", "10:61", "1.1", "99.99.9999 1:00"}) QVERIFY2(!here.read(QString::fromLatin1(bad), base, true), bad);
    }
    void arrowsChangeThePartUnderTheCursor()
    {
        const auto here = DateWords::of(QLocale(QLocale::German, QLocale::Germany));
        const auto t = at(2026, 1, 31, 23, 59, 59);
        auto s = here.step(t, true, 0, 1); QCOMPARE(s.time.date().month(), 2); QCOMPARE(s.time.date().day(), 1); QCOMPARE(s.start, 0); QCOMPARE(s.length, 2);
        s = here.step(t, true, 4, 1); QCOMPARE(s.time.date(), QDate(2026, 2, 28)); // no 31 February
        s = here.step(t, true, 9, -1); QCOMPARE(s.time.date().year(), 2025);
        s = here.step(t, true, 12, -1); QCOMPARE(s.time.time(), QTime(22, 59, 59)); QCOMPARE(here.write(s.time, true).mid(s.start, s.length), QStringLiteral("22"));
        s = here.step(t, true, 19, -1); QCOMPARE(s.time.time(), QTime(23, 59, 58));
    }
    void namesEveryCommandInPlainWords()
    {
        Stage s; auto *d = s.sample(); const CommandText t(s.c());
        TimerSpec timer; timer.name = QStringLiteral("Break"); s.workspace->timers.set(s.workspace->timers.items() + QList<TimerSpec>{timer});
        const MediaItem picture(QStringLiteral("A"), QStringLiteral("/a"), MediaItem::Kind::Image), sound(QStringLiteral("A"), QStringLiteral("/a"), MediaItem::Kind::Audio);
        const auto id = [] { return QUuid::createUuid(); };
        const QList<Command> all{Command::clear(OutputLayer::VideoInput), Command::clearAll(), Command::clearGroup(id()), Command::look(s.workspace->looks.items().first().id), Command::stageLayout(id(), id()), Command::macro(QStringLiteral("x"), {}), Command::timer(timer.id, Command::TimerCommand::Start), Command::showTimer(timer.id, true), Command::adjustTimer(timer.id, -30), Command::prop(id(), true), Command::media(picture), Command::audio(sound), Command::videoInput(id()), Command::slide(d->path(), d->sequence()[1].cue.id()), Command::nextSlide(), Command::previousSlide(), Command::timeline(d->path(), true), Command::record(true), Command::midi(QList<int>{0x90, 0x3c, 0x64})};
        static const QRegularExpression inside(QStringLiteral("[0-9A-Fa-f]{8}-"));
        for (const auto &x : all) { const auto w = t.title(x); QVERIFY(!w.isEmpty()); QVERIFY2(w.at(0).isUpper(), qPrintable(w)); QVERIFY2(!w.contains(inside), qPrintable(w)); QVERIFY2(!w.contains(u'(') || w.contains(QStringLiteral("C4 (60)")), qPrintable(w)); QVERIFY(!CommandText::symbol(x).isEmpty()); }
        QCOMPARE(t.title(all[6]), QStringLiteral("Start timer “Break”")); QCOMPARE(t.title(all[13]), QStringLiteral("Show “Sample”, slide 2"));
    }
    void listsActions()
    {
        Stage s; s.sample(); TimerSpec timer; timer.name = QStringLiteral("Break"); s.workspace->timers.set(s.workspace->timers.items() + QList<TimerSpec>{timer});
        AutomationModel m(s.c()); ActionList l; std::optional<Command> picked;
        connect(&l, &ActionList::picked, &l, [&](const QVariant &v) { picked = commandOf(v); });
        for (const auto &name : l.sectionNames()) { l.setSection(name); QVERIFY2(l.isTyped() || l.rowList()->count() > 0, qPrintable(name)); }
        l.setSection(QStringLiteral("Presentations")); QVERIFY(l.rowList()->value(l.rowList()->keyAt(0), "leadsOn").toBool()); l.choose(0); QVERIFY(l.isInside()); QCOMPARE(l.presentationName(), QStringLiteral("Sample")); QCOMPARE(l.rowList()->count(), 5); // play, pause and three slides
        l.setSearch(QStringLiteral("third")); QCOMPARE(l.rowList()->count(), 1); l.choose(0); QVERIFY(picked); QCOMPARE(m.text.title(*picked), QStringLiteral("Show “Sample”, slide 3"));
        l.setSearch({}); l.leave(); QVERIFY(!l.isInside());
        l.setSearch(QStringLiteral("BREAK")); QVERIFY(l.rowList()->count() >= 1); l.choose(0); QCOMPARE(*picked, Command::timer(timer.id, Command::TimerCommand::Start));
        l.pickMidi(QStringLiteral("program"), 3, 9, 0); QCOMPARE(*picked, Command::midi(QList<int>{0xc2, 0x09}));
        l.pickMidi(QStringLiteral("note"), 1, 60, 100); QCOMPARE(*picked, Command::midi(QList<int>{0x90, 0x3c, 0x64}));
        QVERIFY(l.pickBytes(QStringLiteral("b0 40 7F"))); QCOMPARE(*picked, Command::midi(QList<int>{0xb0, 0x40, 0x7f}));
        for (const char *bad : {"", "zz", "40 40", "90 3C", "90 3C FF 1"}) QVERIFY2(!l.pickBytes(QString::fromLatin1(bad)), bad);
        l.choose(99); l.choose(-1); m.finish();
    }

    // MARK: The square for the camera

    void squareForTheCamera()
    {
        const auto finder = [](const QrSquare &q, int x, int y) { for (int i = 0; i < 7; ++i) for (int j = 0; j < 7; ++j) { const bool dark = i == 0 || i == 6 || j == 0 || j == 6 || (i > 1 && i < 5 && j > 1 && j < 5); if (q.at(x + i, y + j) != dark) return false; } return true; };
        for (const int n : {1, 14, 15, 26, 42, 62, 84, 106, 122, 152, 180, 213}) {
            const auto q = QrSquare::of(QByteArray(n, 'a')); QVERIFY2(q.size >= 21 && (q.size - 17) % 4 == 0, qPrintable(QString::number(n)));
            QVERIFY(finder(q, 0, 0)); QVERIFY(finder(q, q.size - 7, 0)); QVERIFY(finder(q, 0, q.size - 7)); QVERIFY(q.at(8, q.size - 8));
            for (int i = 8; i < q.size - 8; ++i) { QCOMPARE(q.at(i, 6), i % 2 == 0); QCOMPARE(q.at(6, i), i % 2 == 0); }
        }
        QCOMPARE(QrSquare::of(QByteArray(14, 'a')).size, 21); QCOMPARE(QrSquare::of(QByteArray(15, 'a')).size, 25); QCOMPARE(QrSquare::of(QByteArray(214, 'a')).size, 0);
        // Read by other programs when this was written; it stays so.
        const auto known = QrSquare::of("http://192.168.1.20:8420/#code=ABCD-2345");
        QByteArray bits; for (int i = 0; i < known.dark.size(); ++i) bits.append(known.dark.testBit(i) ? '1' : '0');
        QCOMPARE(QCryptographicHash::hash(bits, QCryptographicHash::Sha256).toHex().left(16), QByteArray("fdb0717427101457"));
        // To let another program read them: AMVON_PICTURES=<folder>
        const auto folder = qEnvironmentVariable("AMVON_PICTURES");
        if (folder.isEmpty()) return;
        int number = 0;
        for (const int n : {1, 14, 15, 26, 40, 60, 80, 100, 120, 150, 178, 213}) {
            const auto words = (QByteArray("http://192.168.1.20:8420/#code=ABCD-2345&") + QByteArray(200, 'x')).left(n); const auto q = QrSquare::of(words);
            QImage i((q.size + 8) * 4, (q.size + 8) * 4, QImage::Format_RGB32); i.fill(Qt::white);
            for (int y = 0; y < q.size; ++y) for (int x = 0; x < q.size; ++x) if (q.at(x, y)) for (int a = 0; a < 16; ++a) i.setPixel((x + 4) * 4 + a % 4, (y + 4) * 4 + a / 4, 0xff000000);
            i.save(folder + QStringLiteral("/qr%1.png").arg(number++));
        }
    }
};
AMVON_TEST(ModelTests)
#include "ModelTests.moc"
