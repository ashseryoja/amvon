#include "../Render/Bench.h"
#include "Receiver.h"
#include "Room.h"
#include "Screens/NDI/Pace.h"
#include "Screens/NDI/SignalOutput.h"
#include <QQuickRenderControl>
#include <algorithm>
#include <numbers>

using namespace amvon;
using namespace amvon::tests;

namespace {
bool like(const std::vector<double> &a, const std::vector<double> &b, double d = 0.012) { for (size_t i = 0; i < b.size(); ++i) if (std::abs(a[i] - b[i]) > d) return false; return true; }
QByteArray said(const std::vector<double> &a) { QStringList l; for (const double x : a) l.append(QString::number(x, 'f', 3)); return l.join(u' ').toUtf8(); }
struct Studio {
    Place place;
    LiveState &live = place.live;
    Studio() { live.setSlideTransition({Transition::Kind::Cut, 0}); }
    explicit Studio(const ProSlide &s) : Studio() { put(s); }
    void put(const ProSlide &s) { LiveSlide l; l.cueID = QStringLiteral("a"); l.slide = s; live.setSlide(l); }
    OutputPlan::Item item(const QString &name, const std::function<void(NDISignal &)> &f = {}, const ProSize &size = {1920, 1080}, int delay = 0)
    {
        auto l = place.ws.screens.items(); l[0].size = size; place.ws.screens.set(l);
        OutputPlan::Item i;
        i.key = {place.screen(), 0}; i.place.kind = OutputPlan::Place::Kind::NDI; i.title = name; i.region = {0, 0, 1, 1}; i.size = size;
        i.target.kind = {OutputTarget::Kind::Type::NDI, 0, name}; i.target.delayFrames = delay; i.target.ndi = NDISignal();
        if (f) f(*i.target.ndi);
        return i;
    }
};
}

/// What needs no NDI on the computer.
class SignalSetupTests : public QObject {
    Q_OBJECT
private slots:
    void sizesAreEven()
    {
        OutputPlan::Item i; i.size = {1921, 1079}; i.region = {0, 0, 1, 1}; QCOMPARE(SignalOutput::size(i), QSize(1922, 1080));
        i.region = {0, 0, 0.5, 1}; QCOMPARE(SignalOutput::size(i), QSize(960, 1080)); i.size = {4, 90000}; QCOMPARE(SignalOutput::size(i), QSize(16, 8192));
    }
    void coloursBecomeStudioVideo()
    {
        QQuickRenderControl control; QQuickWindow window(&control);
        if (!control.initialize() || !window.rhi()) QSKIP("no graphics device");
        auto *rhi = window.rhi();
        // Red, white, black and half see-through green, two pixels each.
        QImage image(8, 2, QImage::Format_RGBA8888_Premultiplied);
        const QRgb four[]{qRgba(255, 0, 0, 255), qRgba(255, 255, 255, 255), qRgba(0, 0, 0, 255), qRgba(0, 128, 0, 128)};
        for (int y = 0; y < 2; ++y) for (int x = 0; x < 8; ++x) { auto *p = image.scanLine(y) + x * 4; const QRgb c = four[x / 2]; p[0] = uchar(qRed(c)); p[1] = uchar(qGreen(c)); p[2] = uchar(qBlue(c)); p[3] = uchar(qAlpha(c)); }
        std::unique_ptr<QRhiTexture> t(rhi->newTexture(QRhiTexture::RGBA8, {8, 2})); QVERIFY(t->create());
        bool isThere = false;
        const auto bytes = [&](NDISignal::Alpha a) {
            auto c = SignalConverter::make(rhi, t.get(), a);
            QRhiCommandBuffer *cb = nullptr;
            rhi->beginOffscreenFrame(&cb);
            if (!isThere) { isThere = true; auto *b = rhi->nextResourceUpdateBatch(); b->uploadTexture(t.get(), image); cb->resourceUpdate(b); }
            const auto f = c->convert(cb);
            rhi->endOffscreenFrame();
            std::vector<int> l; for (qsizetype i = 0; i < f->result.data.size(); ++i) l.push_back(uchar(f->result.data[i]));
            return f->isWhole() ? l : std::vector<int>();
        };
        const auto plain = bytes(NDISignal::Alpha::None);
        QCOMPARE(plain.size(), size_t(32));
        QCOMPARE(std::vector<int>(plain.begin(), plain.begin() + 12), std::vector<int>({102, 63, 240, 63, 128, 235, 128, 235, 128, 16, 128, 16}));
        QVERIFY(plain[13] < 100); QVERIFY(std::equal(plain.begin(), plain.begin() + 16, plain.begin() + 16));
        const auto straight = bytes(NDISignal::Alpha::Straight);
        QCOMPARE(straight.size(), size_t(48)); QCOMPARE(std::vector<int>(straight.begin() + 32, straight.begin() + 40), std::vector<int>({255, 255, 255, 255, 255, 255, 128, 128}));
        QVERIFY(std::abs(straight[13] - 173) < 2); // full green again
        const auto dark = bytes(NDISignal::Alpha::Premultiplied); QCOMPARE(dark[13], plain[13]); QCOMPARE(dark[38], 128);
    }
    void soundWaitsAsLongAsThePicture()
    {
        SignalVoice v; QVERIFY(v.take(0).empty());
        const float four[]{1, 2, 3, 4}; v.add(four, 2); QCOMPARE(v.take(0), std::vector<float>({1, 3, 2, 4})); // one channel after the other
        const std::vector<float> ones(9600, 1.f), twos(960, 2.f);
        v.add(ones.data(), 4800); QVERIFY(v.take(0.1).empty()); v.add(twos.data(), 480);
        const auto s = v.take(0.1); QCOMPARE(s.size(), size_t(960)); QVERIFY(std::all_of(s.begin(), s.end(), [](float x) { return x == 1; }));
        v.empty(); QVERIFY(v.take(0).empty());
    }
};
AMVON_TEST(SignalSetupTests)

/// Real signals, sent and received on this computer only.
class SignalTests : public QObject {
    Q_OBJECT
    static Transition cut() { return {Transition::Kind::Cut, 0}; }
private slots:
    void initTestCase() { if (!Receiver::isPossible()) QSKIP("NDI Tools are not installed"); }
    void cleanup() { QVERIFY(SignalSender::waitForAll(2000)); }
    void coloursAndSizeArriveAsTheyAre_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::newRow("576") << QSize(720, 576); QTest::newRow("1080") << QSize(1920, 1080); QTest::newRow("2160") << QSize(3840, 2160);
    }
    void coloursAndSizeArriveAsTheyAre()
    {
        QFETCH(QSize, size);
        const QList<ProColor> colours{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {1, 1, 1}, {0.5, 0.5, 0.5}, {1, 0.5, 0.1}};
        const double w = size.width() / 6.0;
        QList<ProElement> boxes; for (int i = 0; i < 6; ++i) boxes.append(colorBox({i * w, 0, w, double(size.height())}, colours[i]));
        auto slide = makeSlide(boxes); const ProSize full{double(size.width()), double(size.height())}; slide.setSize(full);
        Studio s(slide); const QString name = QStringLiteral("Test colours %1").arg(size.height());
        SignalOutput o(s.item(name, [](NDISignal &n) { n.rateN = 30000; n.rateD = 1001; }, full), nullptr, {});
        const auto r = Receiver::to(name); QVERIFY(r); const auto p = r->last(); QVERIFY(p);
        QCOMPARE(QSize(p->width, p->height), size); QVERIFY(std::abs(p->rate - 29.97) < 0.01);
        for (int i = 0; i < 6; ++i) { const auto got = p->colour((i + 0.5) / 6, 0.5); QVERIFY2(like(got, {colours[i].r, colours[i].g, colours[i].b, 1}), QByteArray::number(i) + ": " + said(got)); }
    }
    void wordsStaySharp()
    {
        Studio s(makeSlide({textBox(QStringLiteral("t"), words(QStringLiteral("Small sharp words, 0123456789"), QStringLiteral("Helvetica"), 48), {0, 0, 1920, 1080})}));
        const auto i = s.item(QStringLiteral("Test sharp"));
        SignalOutput o(i, nullptr, {});
        const auto r = Receiver::to(QStringLiteral("Test sharp")); QVERIFY(r); const auto p = r->last(12); QVERIFY(p);
        FrameRenderer f({1920, 1080}); auto *own = new OutputSurface(i, f.root()); own->setSize({1920, 1080}); own->refresh();
        const QImage image = f.image(steadySeconds()).convertToFormat(QImage::Format_RGBA8888); delete own;
        QCOMPARE(size_t(image.sizeInBytes()), p->bytes.size());
        double e = 0; const auto *a = image.constBits();
        for (size_t k = 0; k < p->bytes.size(); k += 4) for (const auto &[x, y] : {std::pair(0, 2), {1, 1}, {2, 0}}) { const double d = double(a[k + size_t(x)]) - p->bytes[k + size_t(y)]; e += d * d; }
        const double quality = 10 * std::log10(65025 / std::max(e / (double(p->bytes.size()) * 0.75), 1e-9));
        QVERIFY2(quality > 45, QByteArray::number(quality));
    }
    void theBackgroundCanStayAway_data() { QTest::addColumn<int>("alpha"); QTest::newRow("straight") << int(NDISignal::Alpha::Straight); QTest::newRow("premultiplied") << int(NDISignal::Alpha::Premultiplied); }
    void theBackgroundCanStayAway()
    {
        QFETCH(int, alpha); const auto a = NDISignal::Alpha(alpha);
        Studio s(makeSlide({colorBox({0, 0, 960, 1080}, {1, 0.5, 0, 0.5})})); s.place.ws.screens.edit([](auto &l) { l[0].background = ProColor(0, 0, 1); });
        const QString name = QStringLiteral("Test alpha %1").arg(alpha);
        SignalOutput o(s.item(name, [a](NDISignal &n) { n.alpha = a; }), nullptr, {});
        const auto r = Receiver::to(name); QVERIFY(r); const auto p = r->last(); QVERIFY(p);
        const auto got = p->colour(0.25, 0.5); QVERIFY2(like(got, a == NDISignal::Alpha::Straight ? std::vector<double>{1, 0.5, 0, 0.5} : std::vector<double>{0.5, 0.25, 0, 0.5}, 0.03), said(got));
        QCOMPARE(p->colour(0.75, 0.5), std::vector<double>({0, 0, 0, 0}));
        s.put(makeSlide({colorBox({960, 0, 960, 1080}, {1, 1, 1})})); QTest::qWait(200);
        const auto q = r->last(12); QVERIFY(q);
        QCOMPARE(q->colour(0.25, 0.5), std::vector<double>({0, 0, 0, 0})); QVERIFY(like(q->colour(0.75, 0.5), {1, 1, 1, 1})); // nothing of the slide before is left
    }
    void nobodyWatchingCostsNothing()
    {
        Studio s(makeSlide({}, ProColor(1, 1, 1))); SignalState state;
        SignalOutput o(s.item(QStringLiteral("Test quiet")), nullptr, [&](const SignalState &n) { state = n; });
        QTest::qWait(500); QCOMPARE(o.drawn(), 0); QCOMPARE(o.sender()->counts().sent, 0); QCOMPARE(state.receivers, 0); QCOMPARE(state.state, SignalState::State::Sending);
        auto r = Receiver::to(QStringLiteral("Test quiet")); QVERIFY(r); QVERIFY(r->last()); QTRY_COMPARE(state.receivers, 1); QVERIFY(state.name.contains(QStringLiteral("(Test quiet)")));
        r->light(true, false); QTRY_VERIFY(state.isOnProgram && !state.isOnPreview); r->light(false, false); QTRY_VERIFY(!state.isOnProgram);
        const int drawn = o.drawn(); QVERIFY(r->last(20)); QVERIFY2(o.drawn() - drawn <= 1, "a still picture is drawn once and sent again");
        r.reset(); QTRY_COMPARE(state.receivers, 0); const int sent = o.sender()->counts().sent; QTest::qWait(200); QCOMPARE(o.sender()->counts().sent, sent);
    }
    void aNewSlideArrivesAtOnceAndADelayHoldsItBack_data() { QTest::addColumn<int>("frames"); QTest::newRow("at once") << 0; QTest::newRow("delayed") << 30; }
    void aNewSlideArrivesAtOnceAndADelayHoldsItBack()
    {
        QFETCH(int, frames);
        Studio s(makeSlide({})); const QString name = QStringLiteral("Test delay %1").arg(frames);
        SignalOutput o(s.item(name, {}, {1280, 720}, frames), nullptr, {});
        const auto r = Receiver::to(name); QVERIFY(r); QVERIFY(r->last(frames + 5));
        const double start = steadySeconds(); s.put(makeSlide({}, ProColor(1, 1, 1)));
        double at = 0; while (steadySeconds() - start < 2 && at == 0) if (const auto p = r->picture(); p && p->colour(0.5, 0.5)[0] > 0.9) at = p->at - start;
        qInfo("SPEED a slide arrived after %d ms with a delay of %d frames", int(at * 1000), frames);
        QVERIFY(at > frames / 60.0 && at < frames / 60.0 + 0.15);
    }
    void changesTakeEffect()
    {
        Studio s(makeSlide({}, ProColor(1, 0, 0))); SignalOutput o(s.item(QStringLiteral("Test first")), nullptr, {});
        QVERIFY(Receiver::to(QStringLiteral("Test first")));
        o.update(s.item(QStringLiteral("Test second"), {}, {1280, 720}));
        { const auto r = Receiver::to(QStringLiteral("Test second")); QVERIFY(r); const auto p = r->last(); QVERIFY(p && p->width == 1280 && like(p->colour(0.5, 0.5), {1, 0, 0}));
          o.show(TestPattern::Blue); QTest::qWait(100); const auto q = r->last(10); QVERIFY(q && like(q->colour(0.5, 0.9), {0, 0, 1})); }
        o.update(s.item(QStringLiteral("Test second"), [](NDISignal &n) { n.groups = QStringLiteral("hidden"); }));
        QVERIFY(Receiver::to(QStringLiteral("Test second"), "hidden"));
        bool isGone = false; for (int i = 0; i < 20 && !isGone; ++i) isGone = Receiver::find(QStringLiteral("(Test second)"), 0.3).filter(QStringLiteral("(Test second)")).isEmpty(); QVERIFY(isGone);
        QVERIFY(Receiver::find(QStringLiteral("(Test first)"), 0.5).filter(QStringLiteral("(Test first)")).isEmpty());
    }
    void soundGoesAlongWithoutGaps()
    {
        struct Tone : SoundSource {
            std::shared_ptr<void> listen(std::function<void(const float *, int)> receive) override
            {
                auto isOver = std::make_shared<std::atomic<bool>>(false);
                auto t = std::make_shared<std::thread>([isOver, receive] {
                    Pace clock; const double begin = steadySeconds(); std::vector<float> s(1920);
                    for (int n = 0; !*isOver; ++n) {
                        for (int i = 0; i < 960; ++i) { const auto v = float(std::sin((n * 960.0 + i) * 2 * std::numbers::pi * 1000 / 48000) * 0.5); s[size_t(i) * 2] = v; s[size_t(i) * 2 + 1] = -v; }
                        clock.until(begin + n * 0.02); receive(s.data(), 960);
                    }
                });
                return std::shared_ptr<void>(isOver.get(), [isOver, t](void *) { *isOver = true; t->join(); });
            }
        } tone;
        Studio s(makeSlide({}));
        SignalOutput o(s.item(QStringLiteral("Test sound"), [](NDISignal &n) { n.sendsSound = true; }), &tone, {});
        const auto r = Receiver::to(QStringLiteral("Test sound")); QVERIFY(r); r->sound(0.5); const auto h = r->sound(1.5);
        QCOMPARE(h.rate, 48000); QCOMPARE(h.channels, 2); QVERIFY2(h.samples.size() > 65000 && h.samples.size() < 79000, QByteArray::number(qulonglong(h.samples.size())));
        float peak = 0; for (const float x : h.samples) peak = std::max(peak, std::abs(x)); QVERIFY(std::abs(peak - 0.5f) < 0.02f);
        // A gap would break the even wave: each sample follows from the two before it.
        const auto k = float(2 * std::cos(2 * std::numbers::pi * 1000 / 48000)); int breaks = 0;
        for (size_t i = 2; i < h.samples.size(); ++i) breaks += std::abs(h.samples[i] - (k * h.samples[i - 1] - h.samples[i - 2])) > 0.02f; QCOMPARE(breaks, 0);
    }
    void motionIsEven()
    {
        Studio s(makeSlide({}));
        SignalOutput o(s.item(QStringLiteral("Test pace")), nullptr, {});
        const auto r = Receiver::to(QStringLiteral("Test pace")); QVERIFY(r); QVERIFY(r->last());
        const int d = o.drawn(); const auto before = o.sender()->counts();
        s.live.setSlideTransition({Transition::Kind::Dissolve, 3}); s.put(makeSlide({textBox(QStringLiteral("t"), words(QStringLiteral("Moving"), QStringLiteral("Helvetica"), 300), {0, 0, 1920, 1080})}, ProColor(0.2, 0.3, 0.6)));
        const auto t = r->moments(2.5); const auto after = o.sender()->counts();
        std::vector<double> gaps; for (size_t i = 1; i < t.size(); ++i) gaps.push_back((t[i] - t[i - 1]) * 1000); std::sort(gaps.begin(), gaps.end());
        qInfo("SPEED %d pictures in 2.5 s, drawn %d, late %d, gaps %.0f ms, longest %.0f ms", int(t.size()), o.drawn() - d, after.late - before.late, gaps[gaps.size() / 2], gaps.back());
        QVERIFY(t.size() >= 145); QVERIFY(o.drawn() - d >= 140); QVERIFY(after.late - before.late <= 3); QVERIFY(gaps[gaps.size() * 95 / 100] < 30);
    }
    /// The interface may be busy for a while: what moves goes on.
    void aBusyInterfaceDoesNotStopIt()
    {
        Studio s(makeSlide({})); SignalOutput o(s.item(QStringLiteral("Test busy"), {}, {1280, 720}), nullptr, {});
        const auto r = Receiver::to(QStringLiteral("Test busy")); QVERIFY(r); QVERIFY(r->last());
        s.live.setSlideTransition({Transition::Kind::Dissolve, 3}); s.put(makeSlide({}, ProColor(1, 1, 1))); QTest::qWait(300);
        const int d = o.drawn(); QThread::msleep(1000); const int n = o.drawn() - d;
        qInfo("SPEED %d pictures while the main thread stood still for a second", n); QVERIFY(n >= 55);
    }
};
AMVON_TEST(SignalTests)
#include "SignalTests.moc"
