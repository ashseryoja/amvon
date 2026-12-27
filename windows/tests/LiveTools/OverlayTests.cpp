#include "Bench.h"
#include "Render/ElementStyle.h"
#include "Render/LiveValues.h"
#include "Render/SlideRenderer.h"

using namespace amvon;
using Phase = TimerRun::Phase;

static const ProSize full(1920, 1080);
static ProElement first(const ProSlide &s) { return s.elements().value(0); }
static ProSlide holding(const QList<ProElement> &e) { ProSlide s(full); s.setElements(e); return s; }

class OverlayTests : public QObject {
    Q_OBJECT
private slots:
    // Props
    void severalAtOnceAndOneAtATime()
    {
        Bench b; const auto x = b.prop("X"), y = b.prop("Y");
        b.run(Command::prop(x, true)); b.run(Command::prop(y, true)); b.run(Command::prop(x, true)); QCOMPARE(b.live().props(), QList<QUuid>({x, y}));
        b.run(Command::prop(x, false)); QCOMPARE(b.live().props(), QList<QUuid>{y});
        b.tools->setOnePropAtATime(true); b.run(Command::prop(x, true)); QCOMPARE(b.live().props(), QList<QUuid>{x});
        QVERIFY(b.tools->propRows()->value(text(x), "live").toBool()); QVERIFY(!b.tools->propRows()->value(text(y), "live").toBool());
        b.live().clear(OutputLayer::Props); QVERIFY(b.live().props().isEmpty()); b.run(Command::prop(QUuid::createUuid(), true)); QVERIFY(b.live().props().isEmpty());
    }
    void leavesByItself()
    {
        Bench b; const auto x = b.prop("X", 5), y = b.prop("Y");
        b.run(Command::prop(x, true)); b.run(Command::prop(y, true)); b.pass(4); b.run(Command::prop(x, true)); b.pass(4); QCOMPARE(b.live().props(), QList<QUuid>({x, y})); b.pass(1); QCOMPARE(b.live().props(), QList<QUuid>{y});
    }
    void textKeepsItsStyleAndDraws()
    {
        auto e = first(propArt::text("One", full));
        propArt::setFamily(e, "Georgia"); propArt::setSize(e, 90); propArt::setBold(e, true); propArt::setColor(e, ProColor(1, 0, 0)); propArt::setAlignment(e, ProElement::Alignment::Left);
        propArt::setText(e, ""); propArt::setText(e, "Two\nlines");
        const auto st = propArt::style(e);
        QCOMPARE(RichText::plain(e), "Two\nlines"); QCOMPARE(fontbook::familyOf(st.character.font), "Georgia"); QCOMPARE(st.character.size, 90); QVERIFY(fontbook::isBold(st.character.font)); QCOMPARE(st.character.color, ProColor(1, 0, 0)); QCOMPARE(st.paragraph.alignment, ProElement::Alignment::Left);
        QCOMPARE(e.fontName(), QString("Georgia-Bold")); QCOMPARE(e.fontSize(), 90);
        const auto s = holding({e}), again = propArt::slide(s.raw.encoded()); QCOMPARE(again, s);
        const QImage img = SlideRenderer().draw(again, QSize(192, 108)); QVERIFY(!again.drawsBackground()); QCOMPARE(img.pixelColor(0, 0).alpha(), 0);
    }
    void placesAndShapes()
    {
        for (const auto k : propArt::allShapes) QCOMPARE(propArt::shapeOf(first(propArt::shape(k, full))), k);
        const auto f = first(propArt::shape(propArt::Shape::Ellipse, full)).frame(); const double w = f.width, h = f.height;
        QCOMPARE(propArt::placed(f, {0, 0}, full), ProRect(54, 54, w, h)); QCOMPARE(propArt::placed(f, {2, 2}, full), ProRect(1920 - w - 54, 1080 - h - 54, w, h)); QCOMPARE(propArt::placed(f, {1, 1}, full).x, std::round((1920 - w) / 2));
    }
    void picturesKeepTheirProportions()
    {
        QTemporaryDir d; const QString path = d.filePath("logo.png");
        QImage i(400, 100, QImage::Format_ARGB32_Premultiplied); i.fill(Qt::white); QVERIFY(i.save(path));
        const auto s = propArt::image(path, full); QVERIFY(s);
        const auto f = first(*s).frame(); QCOMPARE(f.width, 400); QCOMPARE(f.height, 100); QCOMPARE(first(*s).fillMedia()->url(), QUrl::fromLocalFile(path)); QVERIFY(!propArt::image("/nothing.png", full));
    }
    void copiesASlideWithoutItsBackground()
    {
        auto s = propArt::text("Song", full); s.setDrawsBackground(true); s.setNotesRTF(QByteArray("x"));
        const auto c = propArt::copy(s, false); QVERIFY(!c.drawsBackground()); QVERIFY(!c.notesRTF()); QCOMPARE(c.elements(), s.elements()); QVERIFY(c.id() != s.id()); QVERIFY(propArt::copy(s, true).drawsBackground());
    }
    void linksToTimersAndTheClock()
    {
        using L = propArt::Link;
        Bench b; const auto id = b.add(Kind::countdown(90)); auto e = first(propArt::text("x", full)); const auto &timers = b.ws().timers.items();
        propArt::setLink(e, {L::Kind::Timer, id}, timers); QCOMPARE(propArt::link(e, timers), (L{L::Kind::Timer, id})); QCOMPARE(LiveValues(b.context.get()).text(e)->text, "1:30");
        propArt::setLink(e, {L::Kind::Clock, {}}, {}); QCOMPARE(propArt::link(e, {}).kind, L::Kind::Clock); QCOMPARE(e.raw.messages(6).size(), 1); QVERIFY(propArt::showsClock(holding({e})));
        propArt::setLink(e, {}, {}); QCOMPARE(propArt::link(e, {}).kind, L::Kind::None); QVERIFY(!LiveValues(b.context.get()).text(e));
    }
    void aClockOnAPropAsksForANewPictureEveryMinute()
    {
        Bench b(FakeClock("2026-03-10T10:00:30")); auto e = first(propArt::text("x", full)); propArt::setLink(e, {propArt::Link::Kind::Clock, {}}, {});
        const auto id = b.prop("Clock"); b.ws().props.editItem(id, [&](PropSpec &p) { p.slide = holding({e}).raw.encoded(); });
        b.run(Command::prop(id, true)); b.engine().update();
        QSignalSpy ticks(&b.live(), &LiveState::timersTicked);
        b.pass(20); QCOMPARE(ticks.size(), 0); b.pass(10); QCOMPARE(ticks.size(), 1); b.pass(30); QCOMPARE(ticks.size(), 1); b.pass(30); QCOMPARE(ticks.size(), 2);
    }

    // The timer on the screen
    QString digits(const Bench &b) const
    {
        if (b.live().shownTimer()) for (const auto &e : b.live().shownTimer()->slide.elements()) if (timerArt::isTimer(e)) if (const auto t = LiveValues(b.context.get()).text(e)) return t->text;
        return {};
    }
    QUuid shown(const Bench &b) const { return b.live().shownTimer() ? b.live().shownTimer()->id : QUuid(); }
    void oneAtATimeAndIndependentOfRunning()
    {
        Bench b; const auto x = b.add(Kind::countdown(300)), y = b.add(Kind::elapsed(0));
        QVERIFY(b.run(Command::showTimer(x, true))); QCOMPARE(shown(b), x); QCOMPARE(digits(b), "5:00"); QCOMPARE(b.phase(x), Phase::Idle); QVERIFY(b.live().isActive(OutputLayer::Timers));
        b.run(start(x)); b.pass(2); QCOMPARE(digits(b), "4:58"); QVERIFY(b.run(Command::adjustTimer(x, 60))); QCOMPARE(digits(b), "5:58");
        b.run(Command::showTimer(y, true)); QCOMPARE(shown(b), y); QCOMPARE(digits(b), "0:00"); QCOMPARE(b.phase(x), Phase::Running);
        b.run(Command::showTimer(x, false)); QCOMPARE(shown(b), y); // hiding another one leaves this one alone
        b.run(Command::clear(OutputLayer::Timers)); QVERIFY(!b.live().shownTimer()); QCOMPARE(b.phase(x), Phase::Running); // leaving the screen does not stop a timer
        b.run(Command::showTimer(x, true)); b.run(Command::clearAll()); QVERIFY(!b.live().shownTimer());
        QVERIFY(!b.run(Command::showTimer(QUuid::createUuid(), true))); QVERIFY(!b.run(Command::adjustTimer(QUuid::createUuid(), 1))); QCOMPARE(b.problems().size(), 2);
    }
    void aTimeOfDayRunsAsSoonAsItIsShown()
    {
        Bench b; const auto id = b.add(Kind::until(10.5 * 3600)); QCOMPARE(b.text(id), "");
        b.run(Command::showTimer(id, true)); QCOMPARE(digits(b), "30:00"); b.pass(1); QCOMPARE(digits(b), "29:59");
    }
    void followsItsLookAndLeavesWithTheTimer()
    {
        Bench b; const auto id = b.add(Kind::countdown(300)); b.run(Command::showTimer(id, true)); const auto before = b.live().shownTimer(); QVERIFY(before);
        QSignalSpy drawn(&b.live(), &LiveState::shownTimerChanged);
        b.pass(1); QCOMPARE(drawn.size(), 0); // a second is no reason to make the slide again
        auto s = timerArt::slide(b.tools->settings->config().timerLook, full); QCOMPARE(s, timerArt::slide(TimerLook(), full));
        auto l = s.elements(); propArt::setColor(l[0], ProColor(1, 0, 0)); auto f = l[0].frame(); f.y = 10; l[0].setFrame(f); s.setElements(l);
        b.tools->settings->edit([&](auto &c) { c.timerLook.slide = s.raw.encoded(); }); b.engine().update();
        const auto now = first(b.live().shownTimer()->slide); QCOMPARE(propArt::style(now).character.color, ProColor(1, 0, 0)); QCOMPARE(now.frame().y, 10); QCOMPARE(digits(b), "5:00");
        b.ws().timers.editItem(id, [](TimerSpec &t) { t.name = "Renamed"; }); b.engine().update(); QCOMPARE(digits(b), "5:00");
        b.ws().timers.set({}); b.engine().update(); QVERIFY(!b.live().shownTimer());
    }
    void theSlideEditorCannotLoseTheTime()
    {
        TimerSpec t; t.name = "T"; t.kind = Kind::countdown(5); const QList<TimerSpec> timers{t}; const propArt::Link mine{propArt::Link::Kind::Timer, t.id};
        auto shows = [&](const ProSlide &s) { TimerLook l; l.slide = timerArt::repaired(s).raw.encoded(); int n = 0; for (const auto &e : timerArt::slide(l, t, full).elements()) if (propArt::link(e, timers) == mine) ++n; return n; };
        QCOMPARE(shows(timerArt::standard(full)), 1); QCOMPARE(shows(ProSlide(full)), 1); QCOMPARE(shows(propArt::text("Words", full)), 1); QCOMPARE(shows(propArt::shape(propArt::Shape::Ellipse, full)), 1);
        auto named = first(propArt::text("Words", full)); propArt::setLink(named, mine, timers); QCOMPARE(shows(holding({first(propArt::text("Starts in", full)), named})), 1);
        QCOMPARE(RichText::plain(first(timerArt::shown(timerArt::standard(full), "12:00"))), "12:00");
    }

    // Timers in files
    ProElement linked(const QUuid &id, const std::function<void(WireMessage &)> &format, const QList<std::pair<double, ProColor>> &colors = {}) const
    {
        auto e = first(propArt::text("stored", full)); WireMessage m;
        m.edit({3}, [&](WireMessage &t) {
            t.setMessage(1, uuidMessage(amvon::text(id))); t.setString(2, "Timer 1"); t.edit({3}, format);
            QList<WireMessage> l; for (const auto &[at, c] : colors) { WireMessage x; x.setReal(1, at); x.setMessage(2, c.raw()); l.append(x); } t.setMessages(5, l);
        });
        e.raw.setMessages(6, {m});
        return e;
    }
    static void usual(WireMessage &f) { f.setInt(2, 2); f.setInt(3, 2); }
    void theFormatOfTheFileWins()
    {
        Bench b; const auto id = b.add(Kind::countdown(60)); const LiveValues v(b.context.get());
        // What every timer text in ProPresenter starts with: two digits for minutes and seconds.
        const auto e = linked(id, usual); QCOMPARE(v.text(e)->text, "01:00"); QCOMPARE(b.text(id), "1:00");
        b.run(start(id)); b.pass(1); QCOMPARE(v.text(e)->text, "00:59"); QCOMPARE(v.text(linked(QUuid::createUuid(), usual))->text, "00:59"); // found by name
        b.ws().timers.set({}); b.engine().update(); QVERIFY(!v.text(e)); // a timer nobody has leaves the stored words
    }
    void tenthsOnlyWhileSomethingShowsThem()
    {
        Bench b; const auto id = b.add(Kind::countdown(60)); b.run(start(id)); b.pass(0.35); QCOMPARE(b.live().timerSeconds().value(id), 60);
        const auto e = linked(id, [](WireMessage &f) { usual(f); f.setInt(4, 1); });
        LiveSlide s; s.cueID = "x"; s.slide = holding({e}); b.live().setSlide(s); b.engine().update();
        QCOMPARE(b.live().timerSeconds().value(id), 59.7); QCOMPARE(LiveValues(b.context.get()).text(e)->text, "00:59.7"); QCOMPARE(b.text(id), "1:00");
        b.live().setSlide({}); b.engine().update(); QCOMPARE(b.live().timerSeconds().value(id), 60);
    }
    void coloursOfTheFile()
    {
        Bench b; const auto id = b.add(Kind::countdown(60)); const ProColor red(1, 0, 0);
        b.run(start(id)); b.pass(55); QCOMPARE(LiveValues(b.context.get()).text(linked(id, usual, {{30, ProColor::white()}, {10, red}}))->styleAt(0).character.color, red);
    }
    /// An action in a song from another computer brings what its timer counts.
    void aSongBringsItsTimer()
    {
        Bench b, other; const auto id = other.add(Kind::countdown(90), true); other.ws().timers.editItem(id, [](TimerSpec &t) { t.name = "Welcome"; });
        auto *d = b.context->documents()->create("Song", b.ws().libraries()[0]); other.addAction(d, start(id)); other.addAction(d, Command::adjustTimer(id, 30));
        const QString cue = d->sequence()[0].cue.id();
        QVERIFY(b.context->commands()->show(cue, d)); QCOMPARE(b.ws().timers.items().size(), 1);
        const auto t = b.ws().timers.items()[0]; QCOMPARE(t.name, "Welcome"); QCOMPARE(t.kind, Kind::countdown(90)); QVERIFY(t.allowsOverrun); QCOMPARE(t.id, id);
        b.engine().update(); QCOMPARE(b.phase(id), Phase::Running); QCOMPARE(b.text(id), "2:00");
        b.context->commands()->show(cue, d); QCOMPARE(b.ws().timers.items().size(), 1);
    }
};
AMVON_TEST(OverlayTests)
#include "OverlayTests.moc"
