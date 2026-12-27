#include "Slides.h"
#include "Render/SlideParts.h"

using namespace amvon;
using namespace amvon::tests;

class LiveValuesTests : public QObject {
    Q_OBJECT
    static QList<bool> shown(const BuildSchedule &p, const QStringList &ids, int step) { QList<bool> o; for (const auto &i : ids) o.append(p.isShown(i, step)); return o; }
private slots:
    void buildsCountClicksAndTimes()
    {
        auto a = colorBox({0, 0, 600, 1080}, red), b = colorBox({660, 0, 600, 1080}, green), c = colorBox({1320, 0, 600, 1080}, blue);
        setBuildIn(a, build(ProBuild::Start::OnClick)); setBuildIn(b, build(ProBuild::Start::AfterPrevious, 1, {Transition::Kind::Dissolve, 1})); setBuildOut(c, build(ProBuild::Start::OnClick));
        auto s = makeSlide({a, b, c});
        setBuildOrder(s, {buildIn(a)->id, buildIn(b)->id, buildOut(c)->id});
        const BuildSchedule p(s);
        QCOMPARE(p.clicks, 2);
        QCOMPARE(p.events.size(), 3);
        QCOMPARE(p.events[0].step, 1); QCOMPARE(p.events[1].step, 1); QCOMPARE(p.events[2].step, 2); QCOMPARE(p.events[1].begin, 1.0);
        const QStringList ids{a.id(), b.id(), c.id()};
        QCOMPARE(shown(p, ids, 0), QList<bool>({false, false, true})); QCOMPARE(shown(p, ids, 1), QList<bool>({true, true, true})); QCOMPARE(shown(p, ids, 2), QList<bool>({true, true, false}));
    }
    void buildsWithoutAnOrderFollowTheObjects()
    {
        auto a = colorBox({0, 0, 600, 1080}, red), b = colorBox({660, 0, 600, 1080}, green);
        setBuildIn(a, build(ProBuild::Start::OnClick)); setBuildIn(b, build(ProBuild::Start::WithSlide, 0.5, {Transition::Kind::Dissolve, 1}));
        const BuildSchedule p(makeSlide({a, b}));
        QCOMPARE(p.clicks, 1);
        QCOMPARE(p.events.last().step, 0); QCOMPARE(p.events.last().begin, 0.5);
        QVERIFY(!p.isShown(b.id(), -1)); QVERIFY(p.isShown(b.id(), 0));
    }
    void buildsStayUnderACommonStyle()
    {
        auto e = textBox(QStringLiteral("Main"), words(QStringLiteral("a")));
        setBuildIn(e, build(ProBuild::Start::OnClick));
        const auto theme = makeSlide({textBox(QStringLiteral("Main"), words(QStringLiteral("x"), QStringLiteral("Georgia"), 100))});
        QCOMPARE(BuildSchedule(ThemeSource::apply(theme, makeSlide({e}))).clicks, 1);
    }
    void aClickRunsTheNextBuild()
    {
        Place p;
        auto a = colorBox({0, 0, 600, 1080}, red);
        setBuildIn(a, build(ProBuild::Start::OnClick));
        QVERIFY(!builds::advance(&p.live));
        LiveSlide s; s.slide = makeSlide({a});
        p.live.setSlide(s);
        QVERIFY(builds::advance(&p.live)); QCOMPARE(p.live.slide()->buildStep, 1); QCOMPARE(p.live.slide()->stamp, s.stamp);
        QVERIFY(!builds::advance(&p.live));
        p.live.setAnnouncement(s);
        QVERIFY(builds::advanceAnnouncement(&p.live)); QVERIFY(!builds::advanceAnnouncement(&p.live));
    }
    void aTransitionSwitchedOffInTheFileDoesNotCount()
    {
        auto s = makeSlide({});
        QVERIFY(!builds::ownTransition(s));
        setTransition(s, Transition{Transition::Kind::Dissolve, 9});
        QCOMPARE(builds::ownTransition(s)->duration, 9.0);
        s.raw.edit({5, 3}, [](WireMessage &m) { m.setBool(2, false); });
        QVERIFY(!builds::ownTransition(s));
        setTransition(s, Transition{Transition::Kind::Cut, 0});
        QCOMPARE(builds::ownTransition(s)->kind, Transition::Kind::Cut);
    }

    void linkedTexts_data()
    {
        QTest::addColumn<int>("number"); QTest::addColumn<int>("which"); QTest::addColumn<int>("mode"); QTest::addColumn<QString>("name"); QTest::addColumn<QString>("want");
        const auto row = [](const char *title, int n, const QString &want, int which = 0, int mode = 0, const QString &name = {}) { QTest::newRow(title) << n << which << mode << name << want; };
        row("words", 10, QStringLiteral("Every colour finds its name\nКаждый цвет находит имя"));
        row("next words", 10, QStringLiteral("Hold the note and let it go\nДержи ноту и отпусти"), 1);
        row("one box", 10, QStringLiteral("Каждый цвет находит имя"), 0, 2, QStringLiteral("Second"));
        row("stage message", 11, {}); row("video", 12, QStringLiteral("1:05")); row("audio", 23, QStringLiteral("1:00:01")); row("group", 15, QStringLiteral("Verse 1"));
        row("number", 22, QStringLiteral("2")); row("left", 22, QStringLiteral("2"), 1); row("total", 22, QStringLiteral("4"), 2);
        row("name", 24, QStringLiteral("Morning light")); row("timecode", 33, QStringLiteral("01:00:00:00")); row("recording", 20, QStringLiteral("Recording"));
    }
    void linkedTexts()
    {
        QFETCH(int, number); QFETCH(int, which); QFETCH(int, mode); QFETCH(QString, name); QFETCH(QString, want);
        Place p;
        auto *doc = p.context.documents()->document(song(p.ws));
        QVERIFY(doc && p.context.commands()->show(doc->sequence()[1].cue.id(), doc));
        p.live.setVideoRemaining(65); p.live.setAudioRemaining(3601); p.live.setTimecode(QStringLiteral("01:00:00:00")); p.live.setRecording(true);
        const auto l = link(number, [&](WireMessage &m) { if (which) m.setInt(1, which); if (mode) { m.setInt(2, mode); m.setString(4, name); } });
        QCOMPARE(LiveValues(&p.context).string(l).value_or(QStringLiteral("nothing")), want);
    }
    void clocksShowTheTime()
    {
        Place p;
        const LiveValues v(&p.context);
        QVERIFY(!v.string(link(4))->isEmpty());
        const auto full = v.string(link(4, [](WireMessage &m) { m.edit({5}, [](WireMessage &f) { f.setInt(3, 2); f.setBool(4, true); }); }));
        const QRegularExpression two(QStringLiteral("^\\d{1,2}\\D\\d{2}\\D\\d{2}$"));
        QVERIFY2(two.match(*full).hasMatch(), qPrintable(*full));
        const auto day = v.string(link(4, [](WireMessage &m) { m.edit({5}, [](WireMessage &f) { f.setInt(2, 3); }); }));
        QVERIFY2(day->contains(QString::number(QDate::currentDate().year())) && !day->contains(QLocale::system().dayName(QDate::currentDate().dayOfWeek())), qPrintable(*day));
        QVERIFY(LiveValues::followsClock(makeSlide({[] { auto e = textBox({}, words(QStringLiteral("x"))); setTextLink(e, link(4)); return e; }()})));
    }
    void timersFollowTheFormatOfTheFile_data()
    {
        QTest::addColumn<double>("seconds"); QTest::addColumn<QList<int>>("format"); QTest::addColumn<QString>("words"); QTest::addColumn<QString>("want");
        QTest::newRow("minutes") << 65.0 << QList<int>{0, 1, 2, 0} << QString() << "1:05";
        QTest::newRow("long") << 65.0 << QList<int>{2, 2, 2, 0} << QString() << "00:01:05";
        QTest::newRow("hours gone while zero") << 65.0 << QList<int>{3, 2, 2, 0} << QString() << "01:05";
        QTest::newRow("only seconds") << 125.0 << QList<int>{0, 0, 1, 0} << QString() << "125";
        QTest::newRow("tenths") << 5.25 << QList<int>{0, 0, 1, 1} << QString() << "5.3";
        QTest::newRow("past the end") << -9.0 << QList<int>{0, 1, 2, 0} << QString() << "-0:09";
        QTest::newRow("words") << 65.0 << QList<int>{0, 1, 2, 0} << "Starts in ${timer}!" << "Starts in 1:05!";
        QTest::newRow("words without a place") << 65.0 << QList<int>{0, 1, 2, 0} << "Starts" << "1:05";
    }
    void timersFollowTheFormatOfTheFile()
    {
        QFETCH(double, seconds); QFETCH(QList<int>, format); QFETCH(QString, words); QFETCH(QString, want);
        Place p;
        TimerSpec t; t.name = QStringLiteral("T");
        p.ws.timers.set({t});
        p.live.setTimerSeconds({{t.id, seconds}}); p.live.setTimerText({{t.id, QStringLiteral("own")}});
        const auto l = link(3, [&](WireMessage &m) { m.setString(2, QStringLiteral("T")); if (!words.isEmpty()) m.setString(4, words); m.edit({3}, [&](WireMessage &f) { for (int i = 0; i < 4; ++i) f.setInt(i + 1, format[i]); }); });
        QCOMPARE(LiveValues(&p.context).string(l).value_or(QString()), want);
        QCOMPARE(LiveValues(&p.context).string(link(3, [](WireMessage &m) { m.setString(2, QStringLiteral("T")); })).value_or(QString()), QStringLiteral("own"));
        QVERIFY(!LiveValues(&p.context).string(link(3, [](WireMessage &m) { m.setString(2, QStringLiteral("nobody has it")); })));
    }
    void timersTakeTheirColours()
    {
        Place p;
        TimerSpec t; t.name = QStringLiteral("T"); t.kind = TimerSpec::Kind::countdown(60);
        p.ws.timers.set({t});
        auto e = textBox({}, words(QStringLiteral("0:00")));
        setTextLink(e, link(3, [](WireMessage &m) {
            m.setString(2, QStringLiteral("T")); m.edit({3}, [](WireMessage &f) { f.setInt(2, 1); f.setInt(3, 2); });
            QList<WireMessage> all;
            for (const auto &[at, c] : {std::pair(30.0, green), std::pair(10.0, red)}) { WireMessage x; x.setReal(1, at); x.setMessage(2, c.raw()); all.append(x); }
            m.setMessages(5, all);
        }));
        const auto color = [&](double s) { p.live.setTimerSeconds({{t.id, s}}); return LiveValues(&p.context).text(e)->runs[0].style.character.color; };
        QCOMPARE(color(40), ProColor::white()); QCOMPARE(color(30), green); QCOMPARE(color(11), green); QCOMPARE(color(10), red); QCOMPARE(color(-5), red);
        auto plain = textBox({}, words(QStringLiteral("0:00")));
        setTextLink(plain, link(3, [](WireMessage &m) { m.setString(2, QStringLiteral("T")); }));
        p.live.setTimerText({{t.id, QStringLiteral("1:00")}});
        QCOMPARE(LiveValues(&p.context).text(plain)->runs[0].style.character.color, ProColor::white());
        p.live.setTimerColor({{t.id, blue}});
        QCOMPARE(LiveValues(&p.context).text(plain)->runs[0].style.character.color, blue);
        QCOMPARE(LiveValues::words(LiveValues(&p.context).withTimers(makeSlide({plain}))), QStringLiteral("1:00"));
    }
    void conditionsShowAndHide()
    {
        using C = ProVisibility::Condition;
        using M = ProVisibility::Mode;
        Place p;
        const LiveValues v(&p.context);
        const auto with = [](M m, const QList<C> &c) { auto e = colorBox({0, 0, 1920, 1080}, red); ProVisibility x; x.mode = m; x.conditions = c; setVisibility(e, x); return e; };
        C video; video.kind = C::Kind::Video;
        C recording; recording.kind = C::Kind::Recording;
        C other; other.kind = C::Kind::Other;
        QVERIFY(!v.isVisible(with(M::All, {video}))); p.live.setVideoRemaining(10); QVERIFY(v.isVisible(with(M::All, {video})));
        QVERIFY(!v.isVisible(with(M::All, {video, recording}))); QVERIFY(v.isVisible(with(M::Any, {video, recording}))); QVERIFY(!v.isVisible(with(M::None, {video})));
        QVERIFY2(v.isVisible(with(M::All, {other})), "a condition nobody can judge does not hide anything");
        auto hidden = colorBox({0, 0, 1, 1}, red); hidden.setHidden(true); QVERIFY(!v.isVisible(hidden));
        // A box that shows itself only while another one has words.
        auto name = textBox(QStringLiteral("Name"), words(QStringLiteral("Anna")));
        C has; has.kind = C::Kind::Element; has.name = QStringLiteral("name");
        auto s = makeSlide({name, with(M::All, {has})});
        QVERIFY(v.isVisible(s.elements()[1], &s));
        name.setRtf(words({})); s = makeSlide({name, with(M::All, {has})});
        QVERIFY(!v.isVisible(s.elements()[1], &s));
    }
    void timerConditions()
    {
        using C = ProVisibility::Condition;
        Place p;
        TimerSpec t; t.name = QStringLiteral("T");
        p.ws.timers.set({t});
        const auto holds = [&](ProVisibility::Playing w) { C c; c.kind = C::Kind::Timer; c.name = QStringLiteral("T"); c.playing = w; ProVisibility x; x.conditions = {c}; auto e = colorBox({0, 0, 1, 1}, red); setVisibility(e, x); return LiveValues(&p.context).isVisible(e); };
        p.live.setTimerText({{t.id, QStringLiteral("0:05")}});
        QVERIFY(holds(ProVisibility::Playing::HasTimeLeft)); QVERIFY(!holds(ProVisibility::Playing::HasEnded)); QVERIFY(!holds(ProVisibility::Playing::IsRunning));
        p.live.setTimerText({{t.id, QStringLiteral("0:04")}});
        QVERIFY(holds(ProVisibility::Playing::IsRunning)); QVERIFY(!holds(ProVisibility::Playing::IsStopped));
        p.live.setTimerText({{t.id, QStringLiteral("0:00")}});
        QVERIFY(holds(ProVisibility::Playing::HasEnded)); QVERIFY(!holds(ProVisibility::Playing::HasTimeLeft));
    }

    void everyStageValue()
    {
        using T = StageLayoutSpec::Content::Type;
        using K = StageValues::Value::Kind;
        Place p;
        auto *doc = p.context.documents()->document(song(p.ws));
        QVERIFY(p.context.commands()->show(doc->sequence()[0].cue.id(), doc));
        TimerSpec t; t.name = QStringLiteral("T");
        p.ws.timers.set({t});
        p.live.setTimerText({{t.id, QStringLiteral("0:09")}}); p.live.setTimerColor({{t.id, red}}); p.live.setVideoRemaining(5); p.live.setAudioRemaining(70); p.live.setTimecode(QStringLiteral("00:00:01:00"));
        auto on = *p.live.slide();
        on.slide.setNotesRTF(words(QStringLiteral("Bring the choir"))); on.next->setNotesRTF(words(QStringLiteral("Sit down")));
        p.live.setSlide(on);
        const StageValues v(&p.context);
        const auto text = [&](T type, const QUuid &id = {}) { StageLayoutSpec::Content c; c.type = type; c.id = id; c.text = QStringLiteral("Fixed"); const auto x = v.value(c); return x.kind == K::Text ? x.text : QStringLiteral("not a text"); };
        QCOMPARE(text(T::Text), QStringLiteral("Fixed")); QCOMPARE(text(T::CurrentSlideText), QStringLiteral("Morning light on quiet water\nУтренний свет на тихой воде")); QCOMPARE(text(T::NextSlideText), QStringLiteral("Every colour finds its name\nКаждый цвет находит имя"));
        QCOMPARE(text(T::CurrentNotes), QStringLiteral("Bring the choir")); QCOMPARE(text(T::NextNotes), QStringLiteral("Sit down")); QCOMPARE(text(T::Timer, t.id), QStringLiteral("0:09")); QCOMPARE(text(T::VideoCountdown), QStringLiteral("0:05"));
        QCOMPARE(text(T::AudioCountdown), QStringLiteral("1:10")); QCOMPARE(text(T::GroupName), QStringLiteral("Verse 1")); QCOMPARE(text(T::SlideCount), QStringLiteral("1 / 4")); QCOMPARE(text(T::PresentationName), QStringLiteral("Morning light"));
        QCOMPARE(text(T::Timecode), QStringLiteral("00:00:01:00")); QCOMPARE(text(T::CaptureStatus), QStringLiteral("Not recording")); QVERIFY(!text(T::Clock).isEmpty());
        const auto value = [&](T type, const QUuid &id = {}) { StageLayoutSpec::Content c; c.type = type; c.id = id; return v.value(c); };
        QCOMPARE(*value(T::Timer, t.id).color, red);
        QVERIFY(value(T::ScreenPreview, p.screen()).kind == K::Screen); QVERIFY2(value(T::ScreenPreview, p.screen(true)).kind == K::Nothing, "a stage inside a stage would never end");
        QVERIFY(value(T::CurrentSlideImage).slide == on.slide); QVERIFY(value(T::NextSlideImage).slide == *on.next);
        QVERIFY(value(T::ChordChart).kind == K::Nothing); QVERIFY(value(T::StageMessage).kind == K::Nothing);
        const QString chart = p.folder.filePath(QStringLiteral("chart.png"));
        QImage i(40, 40, QImage::Format_RGB32); i.fill(Qt::white); QVERIFY(i.save(chart));
        on.slide.raw.edit({4}, [&](WireMessage &m) { m.setString(1, QUrl::fromLocalFile(chart).toString()); });
        p.live.setSlide(on);
        QVERIFY(value(T::ChordChart).kind == K::File); QVERIFY(files::same(value(T::ChordChart).text, chart));
        p.live.setSlide(std::nullopt);
        QCOMPARE(text(T::CurrentSlideText), QString()); QCOMPARE(text(T::SlideCount), QString());
    }
    void readyLayoutsFitTheScreen()
    {
        const auto all = StageValues::builtIn();
        QCOMPARE(all.size(), 3);
        for (const auto &l : all) for (qsizetype i = 0; i < l.boxes.size(); ++i) {
            const auto f = l.boxes[i].frame.rect();
            QVERIFY(QRectF(0, 0, 1920, 1080).contains(f));
            for (qsizetype k = i + 1; k < l.boxes.size(); ++k) QVERIFY2(!l.boxes[k].frame.rect().intersects(f), qPrintable(l.name));
        }
        Place p;
        p.ws.stageLayouts.set({});
        QCOMPARE(StageValues::layout(p.screen(true), p.ws).name, QStringLiteral("Now and next"));
        p.ws.stageLayouts.set(all);
        p.context.commands()->run(Command::stageLayout(p.screen(true), all[2].id));
        QCOMPARE(StageValues::layout(p.screen(true), p.ws), all[2]);
    }
};
AMVON_TEST(LiveValuesTests)
#include "LiveValuesTests.moc"
