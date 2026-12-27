#include "Automation/Midi/MidiService.h"
#include "Automation/Osc/Osc.h"
#include "Automation/Osc/OscService.h"
#include "Automation/Time/TimecodeService.h"
#include "Stage.h"
#include <QRandomGenerator>
#include <QUdpSocket>

using namespace amvon;
using Rate = Timecode::Rate;

namespace {

MidiMessage midi(const QList<int> &b) { return MidiMessage::from(MidiMessage::bytesOf(b)).value(); }

/// Writes linear timecode the way a tape machine would: a level change at every bit and another inside each 1.
QList<float> ltc(const Timecode &start, int frames, double sampleRate, float level = 0.5f, float noise = 0, double speed = 1)
{
    QList<float> out;
    bool high = false;
    double edge = 0;
    const double half = sampleRate / (Timecode::perSecond(start.rate) * speed) / 160;
    QRandomGenerator random(7);
    for (int f = 0; f < frames; ++f) {
        const auto t = Timecode::fromCount(start.count() + f, start.rate);
        std::array<int, 80> bits{};
        const auto put = [&](int v, int at, int w) { for (int i = 0; i < w; ++i) bits[size_t(at + i)] = v >> i & 1; };
        put(t.frames % 10, 0, 4); put(t.frames / 10, 8, 2); put(t.rate == Rate::NtscDrop ? 1 : 0, 10, 1); put(t.seconds % 10, 16, 4); put(t.seconds / 10, 24, 3);
        put(t.minutes % 10, 32, 4); put(t.minutes / 10, 40, 3); put(t.hours % 10, 48, 4); put(t.hours / 10, 56, 2); put(0xbffc, 64, 16);
        for (const int b : bits) for (int part = 0; part < 2; ++part) {
            if (part == 0 || b == 1) high = !high;
            edge += half;
            while (double(out.size()) < edge) out.append((high ? level : -level) + (noise > 0 ? float(random.generateDouble() * 2 - 1) * noise : 0));
        }
    }
    return out;
}
Timecode at(int h, int m, int s, int f, Rate r) { Timecode t; t.hours = h; t.minutes = m; t.seconds = s; t.frames = f; t.rate = r; return t; }

/// A sound file with 32 bit numbers, two channels: silence and `right`.
QByteArray wave(const QList<float> &right, int rate)
{
    QByteArray b;
    const auto put = [&](quint32 v, int n) { for (int i = 0; i < n; ++i) b.append(char(v >> (8 * i) & 255)); };
    const quint32 size = quint32(right.size() * 8);
    b += "RIFF"; put(size + 36, 4); b += "WAVEfmt "; put(16, 4); put(3, 2); put(2, 2); put(quint32(rate), 4); put(quint32(rate) * 8, 4); put(8, 2); put(32, 2); b += "data"; put(size, 4);
    for (const float x : right) { const float both[] = {0, x}; b.append(reinterpret_cast<const char *>(both), 8); }
    return b;
}

/// Devices that come and go as a test wants.
struct Cable {
    QList<MidiPorts::Device> in, out;
    QStringList busy, heard, sending;
    QList<QByteArray> sent;
    MidiPorts::Listener listener;
};
struct FakePorts : MidiPorts {
    Cable *c;
    explicit FakePorts(Cable *c) : c(c) {}
    QList<Device> inputs() const override { return c->in; }
    QList<Device> outputs() const override { return c->out; }
    QStringList listen(const QList<Device> &d) override { c->heard.clear(); QStringList bad; for (const auto &x : d) { if (c->busy.contains(x.name)) bad.append(x.name + QStringLiteral(" is busy")); else c->heard.append(x.name); } return bad; }
    QStringList openOutputs(const QList<Device> &d) override { c->sending.clear(); for (const auto &x : d) c->sending.append(x.name); return {}; }
    void send(const QByteArray &m) override { c->sent.append(m); }
    bool hasOwnPort() const override { return false; }
};

} // namespace

class MidiTests : public QObject {
    Q_OBJECT
    using K = MidiMessage::Kind;
private slots:
    void readsMessages()
    {
        const auto n = midi({0x92, 60, 100}); QVERIFY(n.kind == K::Note); QCOMPARE(n.channel, 3); QCOMPARE(n.number, 60); QCOMPARE(n.value, 100);
        QVERIFY(midi({0x92, 60, 0}).kind == K::NoteOff); QVERIFY(midi({0xb0, 7, 64}).kind == K::Control); QVERIFY(midi({0xcf, 4}).kind == K::Program); QVERIFY(!MidiMessage::from(MidiMessage::bytesOf({60, 100}))); QVERIFY(!MidiMessage::from({}));
        QCOMPARE(MidiMessage::noteName(60), "C4"); QCOMPARE(midi({0x90, 61, 100}).title(), QStringLiteral("note C♯4 (61), velocity 100, channel 1")); QCOMPARE(midi({0xc1, 4}).title(), "program 5, channel 2"); QCOMPARE(midi({0xf0, 0x7f, 1, 0xf7}).title(), "F0 7F 01 F7");
        for (const auto k : {K::Note, K::Control, K::Program}) { const auto m = MidiMessage::from(MidiMessage::make(k, 16, 127, 90)); QVERIFY(m && m->kind == k && m->channel == 16 && m->number == 127); }
    }
    void splitsBytesIntoMessages()
    {
        const auto split = [](const QList<int> &b) { return MidiMessage::split(MidiMessage::bytesOf(b)); };
        const auto s = split({0x90, 60, 100, 0xc0, 5, 0xf0, 0x7f, 1, 0xf7, 0xf8}); QVERIFY(s); QCOMPARE(*s, (QList<QByteArray>{MidiMessage::bytesOf({0x90, 60, 100}), MidiMessage::bytesOf({0xc0, 5}), MidiMessage::bytesOf({0xf0, 0x7f, 1, 0xf7}), MidiMessage::bytesOf({0xf8})}));
        for (const QList<int> &bad : {QList<int>{60, 100}, {0x90, 60}, {0x90, 60, 200}, {0xf0, 1, 2}, {0xf4}, {}}) QVERIFY(!split(bad));
    }
    void putsAStreamTogether()
    {
        MidiStream s; QList<QList<int>> got;
        // Running status, a clock tick inside a message, a long message in parts, and one that is cut off.
        for (const int b : {5, 0x90, 60, 100, 62, 0xf8, 90, 0xf0, 0x7f, 1, 0xfe, 0xf7, 0xf0, 9, 0xb1, 7, 64, 8, 65, 0xf1, 0x23, 0x44}) for (const auto &m : s.read(QByteArray(1, char(b)))) got.append(MidiMessage::valuesOf(m.bytes));
        QCOMPARE(got, (QList<QList<int>>{{0x90, 60, 100}, {0xf8}, {0x90, 62, 90}, {0xfe}, {0xf0, 0x7f, 1, 0xf7}, {0xb1, 7, 64}, {0xb1, 8, 65}, {0xf1, 0x23}}));
        QVERIFY(s.read(QByteArray(1, '\xf0') + QByteArray(9000, 'a') + '\xf7').isEmpty()); QCOMPARE(s.read(MidiMessage::bytesOf({0x90, 1, 2})).size(), 1);
    }
    void matchesWhatWasChosen()
    {
        const auto note = midi({0x91, 60, 100}); MidiMapping m; m.number = 60; QVERIFY(m.matches(note, "A")); m.channel = 1; QVERIFY(!m.matches(note, "A")); m.channel = 2; m.device = "B"; QVERIFY(!m.matches(note, "A")); QVERIFY(m.matches(note, "B")); m.isOn = false; QVERIFY(!m.matches(note, "B"));
        const QJsonObject o{{"id", text(m.id)}, {"isOn", false}, {"device", "B"}, {"channel", 2}, {"kind", "note"}, {"number", 60}}; QCOMPARE(json::write(m).toObject(), o); MidiMapping back; QVERIFY(json::read(QJsonValue(o), back)); QCOMPARE(back, m);
    }
    void runsMappingsLearnsAndIgnoresHeldPedals()
    {
        MidiService m; QList<Command> ran; m.run = [&](const Command &c) { ran.append(c); };
        MidiSettings s; MidiMapping note, pedal; note.channel = 1; note.number = 60; note.command = Command::nextSlide(); pedal.kind = K::Control; pedal.number = 64; pedal.command = Command::clearAll(); s.mappings = {note, pedal}; m.setSettings(s);
        const auto play = [&](const QList<int> &b) { m.handle(midi(b), "Keys"); };
        play({0x90, 60, 9}); play({0x90, 60, 0}); play({0x80, 60, 0}); play({0x91, 60, 9}); QCOMPARE(ran, QList{Command::nextSlide()});
        for (const int v : {10, 63, 64, 90, 127, 70, 20, 80}) play({0xb3, 64, v});
        QCOMPARE(ran, (QList{Command::nextSlide(), Command::clearAll(), Command::clearAll()})); QCOMPARE(m.lastReceived(), "control 64 to 80, channel 4"); QCOMPARE(m.lastDevice(), "Keys");
        std::optional<MidiMessage> got; m.learn([&](const MidiMessage &x, const QString &) { got = x; }); play({0x80, 60, 0}); QVERIFY(!got); QVERIFY(m.isLearning()); play({0x90, 60, 9}); QCOMPARE(got->number, 60); QVERIFY(!m.isLearning()); QCOMPARE(ran.size(), 3); play({0x90, 60, 9}); QCOMPARE(ran.size(), 4);
    }
    void devicesComeAndGo()
    {
        Cable cable; cable.in = {{"1", "Keys"}, {"2", "Pads"}}; cable.out = {{"1", "Lamp"}, {"2", "Keys"}}; cable.busy = {"Pads"}; MidiService m; int told = 0; connect(&m, &MidiService::devicesChanged, &m, [&] { ++told; });
        m.open = [&](const MidiPorts::Listener &l, const QString &, QString *) { cable.listener = l; return std::make_unique<FakePorts>(&cable); };
        MidiSettings s; s.outputs = {"Lamp"}; m.setSettings(s); QVERIFY(m.inputs().isEmpty()); QVERIFY(!m.send({0x90, 1, 2})); s.isOn = true; m.setSettings(s); QCOMPARE(m.inputs().size(), 2); QCOMPARE(cable.heard, QStringList{"Keys"}); QCOMPARE(cable.sending, QStringList{"Lamp"}); QCOMPARE(m.problem(), "Pads is busy");
        cable.in = {{"1", "Keys"}}; cable.busy.clear(); const int before = told; cable.listener.changed(); QCOMPARE(told, before + 1); QCOMPARE(m.inputs().size(), 1); QVERIFY(m.problem().isEmpty()); cable.listener.changed(); QCOMPARE(told, before + 1); // nothing new
        s.mutedInputs = {"Keys"}; m.setSettings(s); QVERIFY(cable.heard.isEmpty()); QVERIFY(m.send({0x92, 61, 99, 0xc0, 3})); QCOMPARE(cable.sent.size(), 2); QVERIFY(!m.send({1, 2})); s.isOn = false; m.setSettings(s); QVERIFY(m.inputs().isEmpty());
        m.open = [](const MidiPorts::Listener &, const QString &, QString *e) { *e = "No MIDI here"; return std::unique_ptr<MidiPorts>(); }; s.isOn = true; m.setSettings(s); QCOMPARE(m.problem(), "No MIDI here"); QVERIFY(!m.send({0x90, 1, 2}));
    }
#ifdef Q_OS_MACOS
    /// Through CoreMIDI itself, over ports made for the test.
    void sendsAndReceivesThroughTheSystem()
    {
        const QString name = QStringLiteral("Amvon test ") + text(QUuid::createUuid()).left(6); MidiService a(nullptr, name + " A"), b(nullptr, name + " B"); QSet<QByteArray> got; b.received = [&](const MidiMessage &m) { got.insert(m.bytes); };
        const auto has = [&](const QString &n) { return std::any_of(a.outputs().begin(), a.outputs().end(), [&](const auto &d) { return d.name == n; }); };
        MidiSettings s; s.isOn = true; b.setSettings(s); QVERIFY2(b.problem().isEmpty(), qPrintable(b.problem())); QVERIFY(b.hasOwnPort()); s.outputs = {name + " B"}; a.setSettings(s); QVERIFY(until([&] { return has(name + " B"); })); QVERIFY(!has(name + " A"));
        QVERIFY(a.send({0x92, 61, 99, 0xf0, 0x7f, 1, 2, 3, 4, 5, 6, 7, 0xf7})); QVERIFY(until([&] { return got.size() == 2; })); QCOMPARE(got, (QSet{MidiMessage::bytesOf({0x92, 61, 99}), MidiMessage::bytesOf({0xf0, 0x7f, 1, 2, 3, 4, 5, 6, 7, 0xf7})}));
        b.setSettings({}); QVERIFY(until([&] { return !has(name + " B"); })); // unplugged
    }
#endif
};
AMVON_TEST(MidiTests)

class OscTests : public QObject {
    Q_OBJECT
    using M = OscMessage; using V = OscMessage::Value;
    static M message(const char *a, const QList<V> &v = {}) { return M{QString::fromUtf8(a), v}; }
    static QJsonObject action(const char *a, const QList<V> &v = {}) { return message(a, v).action().value_or(QJsonObject{{"none", true}}); }
    static V s(const char *t) { return QString::fromUtf8(t); }
    static V i(qint64 n) { return n; }
private slots:
    void goesThereAndBack()
    {
        const auto m = message("/amvon/x", {i(-5), 1.5, s("Привет"), true, s("four"), false}); QCOMPARE(m.encoded().size() % 4, 0); QCOMPARE(M::parse(m.encoded()).value(), QList{m}); QCOMPARE(M::parse(QByteArray("/a\0\0", 4)).value(), QList{message("/a")});
    }
    void readsBundles()
    {
        const QByteArray head = QByteArray("#bundle\0", 8) + QByteArray(8, '\0'); const auto part = [](const QByteArray &e) { return QByteArray(3, '\0') + char(e.size()) + e; };
        const auto a = message("/a", {i(1)}), b = message("/b", {s("x")}); const auto d = head + part(a.encoded()) + part(b.encoded()); QCOMPARE(M::parse(d).value(), (QList{a, b})); QVERIFY(!M::parse(d.chopped(4)));
        auto deep = a.encoded(); for (int n = 0; n < 8; ++n) deep = head + part(deep); QVERIFY(!M::parse(deep));
    }
    void refusesDamagedPackets()
    {
        const auto good = message("/abc", {s("text"), i(7)}).encoded(); for (qsizetype n = 1; n < good.size(); ++n) M::parse(good.left(n)); for (qsizetype n = 0; n < good.size(); ++n) { auto d = good; d[n] = char(d[n] ^ 0xff); M::parse(d); }
        for (const auto &bad : {QByteArray(), QByteArray("abc\0", 4), QByteArray("/a\0\0,i\0\0", 8), QByteArray("/a\0\0,s\0\0abcd", 12), QByteArray(9000, '\0'), QByteArray("/a\0x", 4), QByteArray("/a\0\0,z\0\0", 8)}) QVERIFY(!M::parse(bad));
    }
    void turnsAddressesIntoActions()
    {
        const QJsonObject none{{"none", true}}, next{{"action", "next"}};
        QCOMPARE(action("/amvon/next"), next); QCOMPARE(action("/amvon/next", {i(1)}), next); QCOMPARE(action("/amvon/next", {0.0}), none); QCOMPARE(action("/amvon/clear"), (QJsonObject{{"action", "clearAll"}})); QCOMPARE(action("/amvon/clear/media"), (QJsonObject{{"action", "clear"}, {"layer", "media"}}));
        QCOMPARE(action("/amvon/macro", {s("Go")}), (QJsonObject{{"action", "macro"}, {"name", "Go"}})); QCOMPARE(action("/amvon/macro/Go%20now", {i(1)}), (QJsonObject{{"action", "macro"}, {"name", "Go now"}})); QCOMPARE(action("/amvon/playlist", {s("In")}), (QJsonObject{{"action", "playlist"}, {"name", "In"}, {"press", true}})); QCOMPARE(action("/amvon/playlist/In", {i(0)}), none);
        QCOMPARE(action("/amvon/timer/start", {s("T")}), (QJsonObject{{"action", "timer"}, {"do", "start"}, {"name", "T"}})); QCOMPARE(action("/amvon/timer/show/Break", {i(1)}), (QJsonObject{{"action", "timer"}, {"do", "show"}, {"name", "Break"}})); QCOMPARE(action("/amvon/prop", {s("P"), i(0)}), (QJsonObject{{"action", "prop"}, {"name", "P"}, {"on", false}})); QCOMPARE(action("/amvon/prop/P"), (QJsonObject{{"action", "prop"}, {"name", "P"}}));
        QCOMPARE(action("/amvon/transport/audio/seek", {12.0}), (QJsonObject{{"action", "transport"}, {"layer", "audio"}, {"do", "seek"}, {"seconds", 12.0}})); QCOMPARE(action("/amvon/slide", {i(3)}), (QJsonObject{{"action", "slideNumber"}, {"number", 3}})); QCOMPARE(action("/amvon/slide", {std::nan("")}), (QJsonObject{{"action", "slideNumber"}, {"number", 0}})); QCOMPARE(action("/amvon/record", {i(1)}), (QJsonObject{{"action", "record"}, {"on", true}}));
        for (const char *a : {"/other/next", "/amvon/unknown", "/amvon", "/amvon/message", "/amvon/stage"}) QCOMPARE(action(a, {s("Hi")}), none);
    }
    void hearsOnlyAllowedSenders()
    {
        OscService o; const QList<NetworkPlace> places{{"lo0", "This computer", "127.0.0.1"}}; QList<M> got; o.receive = [&](const M &m) { got.append(m); }; QUdpSocket out; const auto send = [&](const QByteArray &d, quint16 port) { out.writeDatagram(d, QHostAddress::LocalHost, port); };
        OscSettings s; s.port = 0; o.apply(s, places); QVERIFY(o.state() == OscService::Kind::Off); s.isOn = true; o.apply(s, places); QVERIFY2(o.state() == OscService::Kind::On, qPrintable(o.problem())); QCOMPARE(o.address(), "127.0.0.1");
        send("junk", o.port()); send(message("/amvon/next").encoded(), o.port()); QVERIFY(until([&] { return got.size() == 1; })); QVERIFY(o.lastAccepted()); QCOMPARE(o.last(), "/amvon/next from 127.0.0.1");
        OscService second; auto taken = s; taken.port = o.port(); second.apply(taken, places); QVERIFY(second.state() == OscService::Kind::Failed); QCOMPARE(second.problem(), QStringLiteral("Port %1 is already used by another program. Choose another port.").arg(taken.port));
        s.allowed = {"10.0.0.1"}; o.apply(s, places); send(message("/amvon/next").encoded(), o.port()); QVERIFY(until([&] { return o.last() == "Ignored a message from 127.0.0.1"; })); QVERIFY(!o.lastAccepted()); QCOMPARE(got.size(), 1); s.interface_ = "en99"; o.apply(s, places); QCOMPARE(o.problem(), "The chosen network is not connected now.");
        QCOMPARE(json::write(OscSettings()).toObject(), (QJsonObject{{"isOn", false}, {"port", 8421}, {"interface", "lo0"}, {"allowed", QJsonArray{"127.0.0.1"}}}));
    }
};
AMVON_TEST(OscTests)

class TimecodeTests : public QObject {
    Q_OBJECT
private slots:
    void countsThereAndBack() { for (const auto r : Timecode::rates()) for (const qint64 c : {0, 1, 29, 1799, 1800, 1801, 17981, 17982, 17983, 107892, 1000003, 2000000}) { const auto t = Timecode::fromCount(c, r); QVERIFY(t.isValid()); QCOMPARE(t.count(), c); } }
    void dropFrameSkipsTheRightNumbers() { const auto t = [](qint64 c) { return Timecode::fromCount(c, Rate::NtscDrop).text(); }; QCOMPARE(t(1799), "00:00:59;29"); QCOMPARE(t(1800), "00:01:00;02"); QCOMPARE(t(17982), "00:10:00;00"); QVERIFY(std::abs(at(1, 0, 0, 0, Rate::NtscDrop).time() - 3600) < 0.01); }
    void readsTypedTimes() { const auto r = Rate::Pal25; QCOMPARE(Timecode::parse("01:02:03:04", r)->count(), 93079); QCOMPARE(Timecode::parse("2:30", r)->time(), 150.0); QCOMPARE(Timecode::parse("90", r)->time(), 90.0); for (const char *b : {"", "abc", "1:2:3:4:5", "00:61:00:00", "00:00:00:25", "25:00:00:00", "-1"}) QVERIFY2(!Timecode::parse(b, r), b); }
    void readsEveryFrame()
    {
        const QList<std::pair<Rate, double>> all{{Rate::Film24, 48000}, {Rate::Pal25, 44100}, {Rate::Video30, 48000}, {Rate::NtscDrop, 48000}, {Rate::Pal25, 96000}};
        for (const auto &[rate, sampleRate] : all) {
            const auto start = at(1, 2, 58, 20, rate); LtcDecoder d(sampleRate); const auto found = d.read(ltc(start, 60, sampleRate));
            // The first frame may be lost while the reader finds the beat, and the last ends with the signal. Without a second frame the rate is unknown.
            QVERIFY2(found.size() >= 57, qPrintable(QString::number(found.size()))); QVERIFY(found.last().timecode.rate == rate); for (qsizetype i = 1; i < found.size(); ++i) QCOMPARE(found[i].timecode.count(), found[i - 1].timecode.count() + 1); QVERIFY(found.last().timecode.count() >= start.count() + 58);
        }
    }
    void copesWithNoiseLevelAndSpeed()
    {
        struct Case { float level, noise; double speed; }; const auto start = at(10, 0, 0, 0, Rate::Pal25);
        for (const auto &c : {Case{0.02f, 0.001f, 1}, Case{0.9f, 0.08f, 1}, Case{0.5f, 0, 0.92}, Case{0.5f, 0, 1.08}}) { LtcDecoder d(48000, Rate::Pal25); const auto f = d.read(ltc(start, 50, 48000, c.level, c.noise, c.speed)); QVERIFY2(f.size() >= 45, qPrintable(QString::number(f.size()))); for (const auto &x : f) QVERIFY(x.timecode.count() >= start.count() && x.timecode.count() < start.count() + 50); }
    }
    void findsNothingInOtherSound()
    {
        LtcDecoder d(48000); QList<float> tone, noise; QRandomGenerator r(3); for (int i = 0; i < 96000; ++i) { tone.append(float(std::sin(i * 0.13))); noise.append(float(r.generateDouble() * 2 - 1)); }
        QVERIFY(d.read(tone).isEmpty()); QVERIFY(d.read(noise).isEmpty()); QVERIFY(d.read(QList<float>(48000, 0.f)).isEmpty()); QVERIFY(d.read(ltc(at(0, 0, 0, 0, Rate::Pal25), 20, 48000)).size() > 14); // and still recovers
    }
    void readsMidiTimecode()
    {
        const auto t = at(13, 45, 52, 21, Rate::Pal25); const QList<int> n{t.frames & 15, t.frames >> 4, t.seconds & 15, t.seconds >> 4, t.minutes & 15, t.minutes >> 4, t.hours & 15, t.hours >> 4 | 1 << 1}; MtcDecoder d;
        for (int i = 0; i < 8; ++i) { const auto x = d.read(midi({0xf1, i << 4 | n[i]})); QCOMPARE(x.has_value(), i == 7); if (x) { QCOMPARE(x->timecode.count(), t.count() + 2); QVERIFY(x->timecode.rate == Rate::Pal25); } }
        for (const int i : {0, 1, 3, 4, 5, 6, 7}) QVERIFY(!d.read(midi({0xf1, i << 4}))); // a lost piece spoils the round
        const auto full = d.read(midi({0xf0, 0x7f, 0x7f, 1, 1, 0x61, 2, 3, 4, 0xf7})); QCOMPARE(full->timecode, at(1, 2, 3, 4, Rate::Video30)); QVERIFY(!full->isRunning);
    }
    void followsAFileThroughTheApp()
    {
        Stage c; TimecodeService s(c.live()); const auto path = c.workspace->root + "/ltc.wav"; QVERIFY(files::write(path, wave(ltc(at(1, 0, 0, 0, Rate::Pal25), 40, 48000), 48000)));
        QList<double> seen; bool ended = false; int texts = 0; s.followed = [&](std::optional<double> t) { if (t) seen.append(*t); else ended = true; }; connect(c.live(), &LiveState::timecodeChanged, &s, [&] { ++texts; });
        TimecodeSettings set; set.file = path; set.channel = 1; s.setSettings(set); s.start(); QVERIFY(until([&] { return s.state() == TimecodeService::State::Locked; })); QVERIFY(c.live()->timecode().startsWith("01:00:0")); QVERIFY(until([&] { return s.progress() > 0.5; }));
        QVERIFY(until([&] { return s.state() == TimecodeService::State::Off; })); QVERIFY(ended); QVERIFY(c.live()->timecode().isEmpty()); QVERIFY2(std::abs(seen.last() - 3601.6) < 0.1, qPrintable(QString::number(seen.last(), 'f', 3))); QVERIFY(std::is_sorted(seen.begin(), seen.end())); QVERIFY2(texts <= 18, qPrintable(QString::number(texts)));
    }
    void saysWhatIsWrong()
    {
        Stage c; TimecodeService s(c.live()); s.start(); QCOMPARE(s.problem(), "Choose a file with timecode."); TimecodeSettings set; set.file = c.workspace->root + "/none.wav"; s.setSettings(set); QCOMPARE(s.problem(), "This file cannot be read as audio."); set.file = c.workspace->root + "/text.wav"; QVERIFY(files::write(*set.file, "not a sound")); s.setSettings(set); QVERIFY(until([&] { return s.state() == TimecodeService::State::Problem; })); QCOMPARE(s.problem(), "This file cannot be read as audio.");
        set.source = TimecodeSettings::Source::Midi; s.setSettings(set); QVERIFY(s.state() == TimecodeService::State::Waiting); s.midi(midi({0xf0, 0x7f, 0x7f, 1, 1, 0x61, 2, 3, 4, 0xf7})); QCOMPARE(c.live()->timecode(), "01:02:03:04"); QVERIFY(until([&] { return s.state() == TimecodeService::State::Waiting; }, 1500)); QVERIFY(c.live()->timecode().isEmpty()); s.stop(); s.midi(midi({0xf0, 0x7f, 0x7f, 1, 1, 0x61, 2, 3, 4, 0xf7})); QVERIFY(!s.current());
        QCOMPARE(json::write(set).toObject(), (QJsonObject{{"source", "midi"}, {"file", *set.file}, {"channel", 0}, {"isFollowed", true}}));
    }
};
AMVON_TEST(TimecodeTests)
#include "SignalTests.moc"
