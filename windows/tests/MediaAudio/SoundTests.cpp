#include "Bench.h"
#include "Support.h"

using namespace amvon;
using namespace amvon::tests;

/// Everything here is measured in the samples that go to the sound cards, to NDI and into recordings.
class SoundTests : public QObject {
    Q_OBJECT
    QTemporaryDir dir;
    QString file(const char *n) const { return dir.filePath(QLatin1String(n)); }
    static std::shared_ptr<SoundClip> read(const QString &p) { auto c = SoundClip::open(p); soon([&] { return c->state() == SoundClip::State::Ready || c->state() == SoundClip::State::Failed; }); return c; }
private slots:
    void fadesTogetherStayEquallyLoud()
    {
        for (double x = 0; x <= 1; x += 0.05) { const double a = sound::loudness(x), b = sound::loudness(1 - x); QVERIFY(std::abs(a * a + b * b - 1) < 1e-9); }
    }
    void aFileIsReadWhole()
    {
        make::sound(file("one.wav"), 1.5, [](double t) { return 0.5 * std::sin(t * 300 * 2 * M_PI); }, 1);
        make::sound(file("cd.wav"), 1.5, [](double t) { return 0.5 * std::sin(t * 300 * 2 * M_PI); }, 2, 44100);
        for (const auto *n : {"one.wav", "cd.wav"}) {
            const auto c = read(file(n));
            QCOMPARE(c->state(), SoundClip::State::Ready);
            QVERIFY2(std::abs(c->length() - 72000) < 60, qPrintable(QString::number(c->length())));
            std::vector<float> s(9600 * 2, 0);
            c->add(4800, 9600, s.data(), 1, 1);
            float top = 0;
            for (const float x : s) top = std::max(top, std::abs(x));
            QVERIFY2(std::abs(top - 0.5f) < 0.01f, qPrintable(QString::number(top)));
        }
        QCOMPARE(read(file("none.wav"))->state(), SoundClip::State::Failed);
        QFile bad(file("bad.mp3")); QVERIFY(bad.open(QIODevice::WriteOnly)); bad.write(QByteArray(5000, 7)); bad.close();
        QCOMPARE(read(file("bad.mp3"))->state(), SoundClip::State::Failed);
    }
    void startsStopsAndJumpsDoNotClick()
    {
        make::tone(file("t.wav"), 4, 200);
        const auto c = read(file("t.wav"));
        Mixer m(true);
        Ear ear(m);
        const auto v = std::make_shared<Voice>(c);
        v->setPart(0, c->length(), 1, 0);
        // In the middle of a wave, where a cut would be heard.
        v->jump(12060); m.add(v);
        v->run(true); pause(0.2); v->jump(48000 + 60); pause(0.2); v->run(false); pause(0.1); v->run(true); pause(0.15); v->setGain(0.2); pause(0.1); v->finish(); pause(0.1);
        const auto s = ear.left();
        const size_t b = begin(s);
        QVERIFY(b < s.size());
        QVERIFY(loudness(s, b + 2400, 2400) > 0.3);
        // A tone of 200 Hz at half volume moves 0.013 a sample at most.
        QVERIFY2(jump(s) < 0.025f, qPrintable(QString::number(jump(s))));
        QVERIFY(loudness(s, s.size() - 2000, 2000) == 0);
    }
    void aLoopIsExact()
    {
        // 100 Hz fits the part exactly: a loop without a gap is one endless tone.
        make::tone(file("loop.wav"), 0.5, 100);
        const auto c = read(file("loop.wav"));
        Mixer m(true);
        Ear ear(m);
        const auto v = std::make_shared<Voice>(c);
        v->setPart(0, 24000, std::nullopt, 0); v->run(true); m.add(v);
        pause(1.7);
        const auto s = ear.left();
        const size_t b = begin(s) + 480;
        QVERIFY(v->turns() >= 3);
        for (size_t i = b; i + 480 < s.size(); i += 97) QVERIFY2(std::abs(s[i] - s[i + 480]) < 0.002f, qPrintable(QString::number(i - b)));
    }
    void aLoopCanDissolveIntoItself()
    {
        make::sound(file("noise.wav"), 1, [r = 1u](double) mutable { r = r * 1664525u + 1013904223u; return (double(r >> 8) / 8388608.0 - 1) * 0.4; });
        const auto c = read(file("noise.wav"));
        Mixer m(true);
        Ear ear(m);
        const auto v = std::make_shared<Voice>(c);
        v->setPart(0, 48000, 3, 14400); v->run(true); m.add(v);
        QVERIFY(soon([&] { return v->isAtEnd(); }));
        const auto s = ear.left();
        const size_t b = begin(s);
        // Three times a second, overlapping by 0.3 s twice.
        size_t e = s.size(); while (e > 0 && s[e - 1] == 0) --e;
        QVERIFY2(std::abs(double(e - b) - 48000 * 2.4) < 300, qPrintable(QString::number(e - b)));
        QCOMPARE(v->turns(), 2);
        const double whole = loudness(s, b + 4800, 9600);
        for (size_t i = b + 4800; i + 4800 < e; i += 2400) { const double l = loudness(s, i, 2400) / whole; QVERIFY2(l > 0.85 && l < 1.15, qPrintable(QStringLiteral("%1 at %2").arg(l).arg(i - b))); }
    }
    /// The end of a track has to be as smooth as its start: measured in what comes out of the mixer.
    void crossfadesAreSmoothAtBothEnds()
    {
        const auto noise = [](unsigned seed) { return [r = seed](double) mutable { r = r * 1664525u + 1013904223u; return (double(r >> 8) / 8388608.0 - 1) * 0.4; }; };
        make::sound(file("a.wav"), 2, noise(1)); make::sound(file("b.wav"), 2, noise(77));
        const auto a = read(file("a.wav")), b = read(file("b.wav"));
        Mixer m(true);
        Ear ear(m);
        const auto x = std::make_shared<Voice>(a), y = std::make_shared<Voice>(b);
        x->setPart(0, a->length(), 1, 0); y->setPart(0, b->length(), 1, 0);
        x->run(true); m.add(x);
        QVERIFY(soon([&] { return x->position() >= 48000; }));
        // The next one comes a little late, as when the interface is busy: the fade still ends with the file.
        pause(0.05);
        x->fade({}, 0, 1); y->fade(0, 1, 1); y->run(true); m.add(y);
        QVERIFY(soon([&] { return x->isAtEnd() && y->level() == 1; }));
        pause(0.4);
        const auto s = ear.left();
        const size_t start = begin(s);
        const double whole = loudness(s, start + 9600, 19200);
        double low = 9, high = 0;
        for (size_t i = start + 38400; i + 4800 < start + 48000 * 2.4; i += 1200) { const double l = loudness(s, i, 4800) / whole; low = std::min(low, l); high = std::max(high, l); }
        QVERIFY2(low > 0.86 && high < 1.14, qPrintable(QStringLiteral("%1 … %2").arg(low).arg(high)));
    }
    void aFadeOutEndsWithTheFile()
    {
        make::tone(file("end.wav"), 1.2, 200);
        const auto c = read(file("end.wav"));
        Mixer m(true);
        Ear ear(m);
        const auto v = std::make_shared<Voice>(c);
        v->setPart(0, c->length(), 1, 0); v->run(true); m.add(v);
        QVERIFY(soon([&] { return v->position() > 40000; }));
        v->fade({}, 0, 3);
        QVERIFY(soon([&] { return v->isAtEnd(); }));
        pause(0.05);
        const auto s = ear.left();
        const size_t e = begin(s) + size_t(c->length());
        QVERIFY2(loudness(s, e - 480, 480) < 0.02, qPrintable(QString::number(loudness(s, e - 480, 480))));
        QVERIFY(loudness(s, e - 9600, 480) > 0.15);
        QVERIFY(jump(s) < 0.025f);
        QCOMPARE(v->level(), 0.0);
    }
    void whatArrivesInPiecesIsHeardWhole()
    {
        Mixer m(true);
        Ear ear(m);
        const auto st = std::make_shared<SoundStream>();
        const auto v = std::make_shared<Voice>(st);
        v->run(true); m.add(v);
        st->restart(1.0);
        const double begun = hostNow();
        std::vector<float> p(2048);
        // Pieces of 21 ms with the uneven steps of a busy computer; the first one begins before the place that was asked for.
        for (int k = 0; k < 60; ++k) {
            const double due = begun + k * 1024 / 48000.0 + (k % 3) * 0.002;
            while (hostNow() < due) QThread::usleep(200);
            for (int i = 0; i < 1024; ++i) p[size_t(i) * 2] = p[size_t(i) * 2 + 1] = float(0.5 * std::sin(double(k * 1024 + i) / 48000 * 200 * 2 * M_PI));
            st->push(p.data(), 1024, 1.0 - 0.005 + k * 1024 / 48000.0);
        }
        pause(0.1);
        const auto s = ear.left();
        const size_t b = begin(s);
        QVERIFY(jump(s) < 0.025f);
        for (size_t i = b + 480; i + 480 < b + 55000; i += 71) QVERIFY2(std::abs(s[i] - s[i + 240 * 1]) < 0.01f, qPrintable(QString::number(i - b)));
        size_t e = s.size(); while (e > 0 && s[e - 1] == 0) --e;
        QVERIFY2(std::abs(double(e - b) - (60 * 1024 - 240)) < 400, qPrintable(QString::number(e - b)));
    }
    void otherRatesAndCards()
    {
        // From 44.1 kHz to ours and on to a card with 96 kHz: the tone keeps its height and strength.
        QAudioFormat f; f.setSampleRate(44100); f.setChannelCount(1); f.setSampleFormat(QAudioFormat::Int16);
        SoundConverter c;
        std::vector<float> all;
        for (int k = 0; k < 40; ++k) {
            QByteArray d(1024 * 2, 0);
            for (int i = 0; i < 1024; ++i) reinterpret_cast<qint16 *>(d.data())[i] = qint16(16000 * std::sin((k * 1024 + i) / 44100.0 * 1000 * 2 * M_PI));
            const auto r = c.convert(QAudioBuffer(d, f));
            all.insert(all.end(), r.begin(), r.end());
        }
        const int n = int(all.size() / 2);
        QVERIFY2(std::abs(n - 40 * 1024 * 48000 / 44100) < 40, qPrintable(QString::number(n)));
        Resampler card; card.prepare(96000); card.feed(all.data(), n);
        std::vector<float> out(size_t(n) * 4 - 200);
        QVERIFY(card.make(out.data(), int(out.size() / 2), 0));
        std::vector<float> l; for (size_t i = 0; i < out.size(); i += 2) l.push_back(out[i]);
        QVERIFY(std::abs(loudness(l, 2000, 40000) - 16000 / 32768.0 / std::sqrt(2)) < 0.003);
        int zero = 0; for (size_t i = 2001; i < 2001 + 48000; ++i) zero += l[i - 1] < 0 && l[i] >= 0;
        QVERIFY2(std::abs(zero - 500) <= 1, qPrintable(QString::number(zero)));
    }
    void listenersHearWhatPlays()
    {
        Bench b;
        std::mutex m;
        std::vector<float> one, two;
        auto first = b.context->sound->listen([&](const float *s, int n) { const std::lock_guard l(m); one.insert(one.end(), s, s + n * 2); });
        auto second = b.context->sound->listen([&](const float *s, int n) { const std::lock_guard l(m); two.insert(two.end(), s, s + n * 2); });
        QElapsedTimer passed; passed.start();
        b.engine->play(b.item(b.tone("tone.wav", 6, 440, 0.4), MediaItem::Kind::Audio));
        const auto start = [&] { const std::lock_guard l(m); for (size_t i = 0; i < one.size(); i += 2) if (std::abs(one[i]) > 0.01f) return int(i / 2); return -1; };
        QVERIFY2(soon([&] { return start() >= 0; }), "the tone arrives");
        pause(1.2);
        const int at = start();
        const std::lock_guard l(m);
        QVERIFY2(std::abs(double(one.size()) / 96000 - double(passed.elapsed()) / 1000) < 0.3 && !two.empty(), "as much sound as time");
        std::vector<float> tone;
        for (size_t i = size_t(at + 9600) * 2; i < one.size(); i += 2) tone.push_back(std::abs(one[i]));
        QVERIFY(tone.size() > 24000);
        QVERIFY(std::abs(*std::max_element(tone.begin(), tone.end()) - 0.4f) < 0.05f);
        for (size_t i = 0; i + 480 <= tone.size(); i += 480) QVERIFY2(*std::max_element(tone.begin() + qsizetype(i), tone.begin() + qsizetype(i) + 480) >= 0.05f, "no holes");
    }
    void nobodyListensNobodyWorks()
    {
        Mixer m(true);
        int heard = 0;
        { auto e = m.listen([&](const float *, int n) { heard += n; }); pause(0.3); }
        const int then = heard;
        QVERIFY2(std::abs(then - 14400) < 2400, qPrintable(QString::number(then)));
        pause(0.1);
        QVERIFY(heard - then <= 480);
    }
};
AMVON_TEST(SoundTests)
#include "SoundTests.moc"
