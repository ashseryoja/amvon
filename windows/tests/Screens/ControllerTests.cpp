#include "Room.h"
#include <QKeyEvent>

using namespace amvon;
using namespace amvon::tests;

namespace {
/// Remembers what would have been on the screens, so no test ever opens a window there.
struct Pretend : OutputPresenter {
    struct Window : ShownOutput {
        Pretend *owner; OutputPlan::Item item; bool takesKeys; OutputEvents events; std::optional<TestPattern> pattern; int updates = 0;
        Window(Pretend *o, const OutputPlan::Item &i, bool k, const OutputEvents &e) : owner(o), item(i), takesKeys(k), events(e) { owner->open.append(this); ++owner->made; }
        ~Window() override { owner->open.removeAll(this); }
        void update(const OutputPlan::Item &i) override { if (i != item) ++updates; item = i; }
        void show(std::optional<TestPattern> p) override { pattern = p; }
    };
    QList<Window *> open;
    int made = 0, labels = 0;
    std::unique_ptr<ShownOutput> present(const OutputPlan::Item &i, bool k, const OutputEvents &e) override { return std::make_unique<Window>(this, i, k, e); }
    void label(const QList<DisplayInfo> &l) override { labels = int(l.size()); }
};
using Answer = OutputController::CoverAnswer;
struct Hall {
    Place place;
    LiveState &live = place.live;
    PretendDisplays displays;
    Pretend *windows = new Pretend;
    OutputController outputs;
    int asked = 0;
    explicit Hall(std::optional<Answer> answer = {}, const QList<DisplayInfo> &l = {builtIn(), projector()}) : displays(l), outputs(&place.context, &displays, nullptr, std::unique_ptr<OutputPresenter>(windows))
    {
        outputs.occupied = [] { return QSet<quint32>{1}; };
        outputs.ask = [this, answer](const DisplayInfo &, std::function<void(Answer)> done) { ++asked; if (answer) done(*answer); };
    }
    ~Hall() { outputs.finish(); }
    void screen(int n, const std::function<void(ScreenSpec &)> &f) { auto l = place.ws.screens.items(); f(l[n]); place.ws.screens.set(l); }
    void send(int n, const DisplayInfo &d) { screen(n, [&](ScreenSpec &s) { assign(s.outputs[0], d); }); }
    void open(int n) { screen(n, [](ScreenSpec &s) { s.outputs[0].kind = {OutputTarget::Kind::Type::Window}; }); }
    void audience(bool on = true) { live.setAudienceEnabled(on); outputs.apply(); }
};
}

class ControllerTests : public QObject {
    Q_OBJECT
    using Kind = OutputPlan::Problem::Kind;
    static QList<Kind> kinds(const OutputPlan &p) { QList<Kind> l; for (const auto &x : p.problems) l.append(x.kind); return l; }
private slots:
    void windowsFollowTheSwitch()
    {
        Hall h; h.send(0, projector()); h.outputs.apply();
        QVERIFY(h.windows->open.isEmpty() && !h.outputs.isKeepingAwake());
        h.audience();
        QVERIFY(h.windows->open.size() == 1 && h.outputs.isKeepingAwake());
        const auto &p = h.windows->open[0]->item.place; QCOMPARE(p.kind, OutputPlan::Place::Kind::Display); QCOMPARE(p.display.id, 2u); QCOMPARE(p.frame, projector().frame); QVERIFY(!h.windows->open[0]->takesKeys);
        h.outputs.apply(); QCOMPARE(h.windows->made, 1); // nothing changed, nothing reopened
        h.audience(false);
        QVERIFY(h.windows->open.isEmpty() && !h.outputs.isKeepingAwake());
    }
    void theSwitchIsHeardByItself()
    {
        Hall h; h.send(0, projector()); h.live.setAudienceEnabled(true); QTRY_COMPARE(h.windows->open.size(), 1);
        h.live.setAudienceEnabled(false); QTRY_COMPARE(h.windows->open.size(), 0);
    }
    void replugging()
    {
        Hall h; h.send(0, projector()); h.audience();
        h.displays.plug({builtIn()});
        QVERIFY2(h.windows->open.isEmpty() && h.live.audienceEnabled(), "stays switched on, so it can come back by itself");
        QCOMPARE(kinds(h.outputs.plan()), QList<Kind>{Kind::Disconnected});
        auto again = projector(); again.id = 77; again.frame.moveLeft(-1920); // another number, another place, the same projector
        h.displays.plug({builtIn(), again});
        QCOMPARE(h.windows->open.size(), 1); QCOMPARE(h.windows->open[0]->item.place.display.id, 77u); QCOMPARE(h.windows->open[0]->item.place.frame.x(), -1920.0);
    }
    void twoAlikeDisplaysAreToldApart()
    {
        auto a = projector(), b = a; a.id = 5; a.uuid = QStringLiteral("L"); b.id = 6; b.uuid = QStringLiteral("R");
        OutputTarget t; assign(t, b);
        a.id = 6; b.id = 5; // the system swapped the numbers
        QCOMPARE(displayOf(t, {a, b})->uuid.value_or(QString()), QStringLiteral("R"));
        t.displayUUID.reset(); t.kind = {OutputTarget::Kind::Type::Display, 99, QStringLiteral("Projector")}; // imported, only the name is known: two candidates are no answer
        QVERIFY(!displayOf(t, {a, b})); QCOMPARE(displayOf(t, {a})->uuid.value_or(QString()), QStringLiteral("L"));
    }
    void operatorDisplayIsNeverCoveredWithoutAYes()
    {
        Hall quiet; quiet.send(0, builtIn()); quiet.audience(); quiet.outputs.apply();
        QVERIFY2(quiet.windows->open.isEmpty() && quiet.asked == 1 && quiet.live.audienceEnabled(), "asked once, and nothing opened while waiting");
        Hall no(Answer::KeepFree); no.send(0, builtIn()); no.audience();
        QVERIFY(no.windows->open.isEmpty() && !no.live.audienceEnabled());
        Hall yes(Answer::Cover); yes.send(0, builtIn()); yes.audience();
        QVERIFY(yes.windows->open.size() == 1 && yes.windows->open[0]->takesKeys);
        Hall window(Answer::Window); window.send(0, builtIn()); window.audience();
        QVERIFY(window.windows->open.size() == 1 && window.windows->open[0]->item.place.kind == OutputPlan::Place::Kind::Window && window.place.ws.screens.items()[0].outputs[0].kind.type == OutputTarget::Kind::Type::Window);
    }
    void aYesLastsUntilOutputsAreOff()
    {
        Hall h(Answer::Cover); h.send(0, builtIn()); h.audience(); h.outputs.apply(); QCOMPARE(h.asked, 1);
        h.audience(false); h.audience(); QCOMPARE(h.asked, 2); QCOMPARE(h.windows->open.size(), 1);
    }
    void escapeTurnsEverythingOff()
    {
        Hall h; h.send(0, projector()); h.open(1); h.live.setStageEnabled(true); h.audience(); QCOMPARE(h.windows->open.size(), 2);
        const auto key = h.windows->open[0]->events.key;
        QVERIFY(key(QKeyEvent(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier)));
        QVERIFY(h.windows->open.isEmpty() && !h.live.audienceEnabled() && !h.live.stageEnabled());
    }
    void keysOnAnOutputChangeSlides()
    {
        Hall h; h.open(0); h.audience();
        QList<Command::Kind> heard; h.place.context.commands()->add([&](const Command &c) { heard.append(c.kind); return true; });
        const auto key = h.windows->open[0]->events.key;
        for (const int k : {Qt::Key_Space, Qt::Key_Right, Qt::Key_PageUp}) QVERIFY(key(QKeyEvent(QEvent::KeyPress, k, Qt::NoModifier)));
        QCOMPARE(heard, QList<Command::Kind>({Command::Kind::NextSlide, Command::Kind::NextSlide, Command::Kind::PreviousSlide}));
        QVERIFY(!key(QKeyEvent(QEvent::KeyPress, Qt::Key_A, Qt::NoModifier))); QVERIFY(!key(QKeyEvent(QEvent::KeyPress, Qt::Key_Right, Qt::ControlModifier)));
        OutputController::preferences()->edit([](auto &l) { l[0].controlsSlidesFromOutputs = false; });
        QVERIFY(!key(QKeyEvent(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier)));
    }
    void closingTheLastWindowSwitchesOff()
    {
        Hall h; h.open(0); h.audience();
        h.windows->open[0]->events.closed(); QTRY_VERIFY(!h.live.audienceEnabled());
        h.outputs.apply(); h.audience(); QCOMPARE(h.windows->made, 2); // it opens again next time
    }
    void nothingAssignedLeadsToTheSetup()
    {
        Hall h; int opened = 0; h.outputs.needsSetup = [&] { ++opened; }; h.audience();
        QVERIFY(opened == 1 && h.windows->open.isEmpty() && !h.live.audienceEnabled());
    }
    void patternsReachTheWindow()
    {
        Hall h; h.open(0); const auto id = h.place.screen(); h.outputs.setPattern(TestPattern::Bars, id); h.audience();
        QCOMPARE(h.windows->open[0]->pattern, std::optional(TestPattern::Bars)); h.outputs.setPattern(std::nullopt, id); QVERIFY(!h.windows->open[0]->pattern);
    }
    void numbersOnDisplays()
    {
        Hall h; h.outputs.keepIdentifying(true); QCOMPARE(h.windows->labels, 2); h.displays.plug({builtIn()}); QCOMPARE(h.windows->labels, 1);
        h.outputs.keepIdentifying(false); QCOMPARE(h.windows->labels, 0); h.outputs.identify(); QCOMPARE(h.windows->labels, 1); QTRY_COMPARE_WITH_TIMEOUT(h.windows->labels, 0, 4000);
    }
    void changesReachTheWindowThatIsThere()
    {
        Hall h; h.send(0, projector()); h.audience(); h.screen(0, [](ScreenSpec &s) { s.outputs[0].gamma = 0.5; }); QTRY_COMPARE(h.windows->open[0]->item.target.gamma, 0.5); QCOMPARE(h.windows->made, 1);
        h.open(0); QTRY_COMPARE(h.windows->made, 2); QCOMPARE(h.windows->open.size(), 1);
    }
};
AMVON_TEST(ControllerTests)
#include "ControllerTests.moc"
