#include "Desk.h"
#include <QSignalSpy>

/// Every property the inspectors write is read back from the bytes of the file, beside fields this app does not know.
class PropertyTests : public QObject {
    Q_OBJECT
    static ProPresentation reopened(const Desk &d) { return *ProPresentation::parse(d.doc->content().encoded()); }
    static ProElement mainOf(const ProPresentation &p) { return p.cues[0].slide()->elements()[0]; }
private slots:
    void objectProperties()
    {
        const ProColor red(1, 0, 0, 0.5);
        ProShadow shadow; shadow.angle = 200; shadow.offset = 9; shadow.blur = 12; shadow.opacity = 0.4; shadow.color = ProColor(0, 0, 1);
        ProGradient grad; grad.angle = 45; grad.stops = {{red, 0}, {ProColor::white(), 0.25}, {ProColor::black(), 1}};
        ProMedia media(QUrl::fromLocalFile("/tmp/none/picture.jpg"), ProMedia::Content::Image);
        setScaling(media, PictureScaling::Fit); setAlignment(media, 3); setBlursEdges(media, true); setFlipped(media, true, false); setCrop(media, ProInsets{0.1, 0.2, 0, 0.3});
        ProVisibility vis; vis.mode = ProVisibility::Mode::Any;
        using C = ProVisibility::Condition;
        C a; a.id = "A"; a.name = "a"; a.on = false; C b; b.kind = C::Kind::Timer; b.id = "B"; b.name = "b"; b.playing = ProVisibility::Playing::HasEnded; C v; v.kind = C::Kind::Video; v.playing = ProVisibility::Playing::IsLooping; C r; r.kind = C::Kind::Recording; r.on = false; C in; in.kind = C::Kind::VideoInput; in.index = 1;
        vis.conditions = {a, b, v, r, in};
        ProLineBackground bar; bar.isEnabled = true; bar.style = ProLineBackground::Style::LongestLine; bar.addedWidth = 20; bar.shiftY = -4;
        ProScroller scroll; scroll.isEnabled = true; scroll.direction = ProScroller::Direction::Up; scroll.rate = 0.8; scroll.repeats = true; scroll.gap = 0.4; scroll.startsOffScreen = true; scroll.fadeStart = 0.1; scroll.fadeEnd = 0.2;
        const ProFeather soft{true, ProFeather::Style::Outside, 0.35};
        struct One { const char *name; std::function<void(ProElement &)> set; std::function<bool(const ProElement &)> check; };
        using E = ProElement;
        const QList<One> list{
            {"frame", [](E &e) { place(e, {10.5, 20, 300, 400}); }, [](const E &e) { return e.frame() == ProRect(10.5, 20, 300, 400); }},
            {"rotation", [](E &e) { e.setRotation(33); }, [](const E &e) { return e.rotation() == 33; }},
            {"opacity", [](E &e) { e.setOpacity(0.4); }, [](const E &e) { return e.opacity() == 0.4; }},
            {"mirror", [](E &e) { setFlipped(e, true, true); }, [](const E &e) { return flippedHorizontally(e) && flippedVertically(e); }},
            {"locks", [](E &e) { e.setLocked(true); e.setHidden(true); setAspectLocked(e, true); }, [](const E &e) { return e.isLocked() && e.isHidden() && isAspectLocked(e); }},
            {"colour", [=](E &e) { e.setFillEnabled(true); fillWith(e, red); }, [=](const E &e) { return e.fillEnabled() && e.fillColor() == red && !fillGradient(e) && !e.fillMedia(); }},
            {"gradient", [=](E &e) { setFillGradient(e, grad); }, [](const E &e) { const auto g = fillGradient(e); return g && g->stops.size() == 3 && g->stops[1].position == 0.25 && g->angle == 45 && !e.fillColor(); }},
            {"media", [=](E &e) { fillWith(e, media); }, [](const E &e) { const auto m = e.fillMedia(); return m && scaling(*m) == PictureScaling::Fit && alignment(*m) == 3 && blursEdges(*m) && flippedHorizontally(*m) && crop(*m) == ProInsets{0.1, 0.2, 0, 0.3} && !fillGradient(e); }},
            {"outline", [=](E &e) { e.setStrokeEnabled(true); e.setStrokeWidth(7); e.setStrokeColor(red); setStrokeStyle(e, 2); }, [=](const E &e) { return e.strokeEnabled() && e.strokeWidth() == 7 && e.strokeColor() == red && strokeStyle(e) == 2; }},
            {"shadow", [=](E &e) { e.setShadowEnabled(true); e.setShadow(shadow); }, [=](const E &e) { return e.shadowEnabled() && e.shadow() == shadow; }},
            {"soft edge", [=](E &e) { setFeather(e, soft); }, [=](const E &e) { return feather(e) == soft; }},
            {"star", [](E &e) { ProShape s{ProShape::Kind::Star, 7, 0.3}; setShape(e, s); }, [](const E &e) { const auto s = shape(e); return s.kind == ProShape::Kind::Star && s.points == 7 && s.inner == 0.3 && e.path().size() == 14; }},
            {"visibility", [=](E &e) { setVisibility(e, vis); }, [=](const E &e) { return visibility(e) == vis; }},
            {"text shadow", [=](E &e) { e.setTextShadowEnabled(true); e.setTextShadow(shadow); }, [=](const E &e) { return e.textShadowEnabled() && e.textShadow() == shadow; }},
            {"vertical", [](E &e) { e.setVerticalAlignment(E::VerticalAlignment::Bottom); }, [](const E &e) { return e.verticalAlignment() == E::VerticalAlignment::Bottom; }},
            {"lines", [](E &e) { e.setLineTransform(E::LineTransform::ReplaceReturns); setLineDelimiter(e, " / "); }, [](const E &e) { return e.lineTransform() == E::LineTransform::ReplaceReturns && lineDelimiter(e) == u" / "; }},
            {"margins", [](E &e) { setMargins(e, {1, 2, 3, 4}); }, [](const E &e) { return margins(e) == ProInsets{1, 2, 3, 4}; }},
            {"bar", [=](E &e) { setLineBackground(e, bar); }, [=](const E &e) { return lineBackground(e) == bar; }},
            {"scrolling", [=](E &e) { setScroller(e, scroll); }, [=](const E &e) { return scroller(e) == scroll; }},
            {"name", [](E &e) { e.setName(QString::fromUtf8("Главный")); }, [](const E &e) { return e.name() == QString::fromUtf8("Главный"); }},
        };
        for (const auto &one : list) {
            Desk d(1);
            auto *e = d.editor();
            e->select({e->elements()[0].id()});
            const auto before = d.doc->content();
            const QString words = RichText::plain(e->elements()[0]);
            e->applySelected(one.name, one.set, true); e->commit();
            const auto p = reopened(d);
            const auto x = mainOf(p);
            QVERIFY2(one.check(x), one.name);
            QVERIFY2(RichText::plain(x) == words && x.raw.string(66) == QStringLiteral("future element"), one.name);
            QCOMPARE(p.cues[0].raw.string(88), "future cue"); QCOMPARE(p.cues[0].slide()->raw.string(77), "future slide");
            QCOMPARE(d.changes(), 1);
            d.doc->undo(); QVERIFY2(d.doc->content() == before, one.name);
        }
    }
    void everyLiveSourceIsReadBack()
    {
        int n = 0;
        for (const auto &s : links::menu()) for (const auto k : s.kinds) {
            Desk d(1);
            auto *e = d.editor();
            e->select({e->elements()[0].id()});
            const ProReference r("11111111-2222-3333-4444-555555555555", "Target");
            e->applySelected("Live text", [&](ProElement &x) { setTextLink(x, links::make(k, r)); }); e->commit();
            const auto x = mainOf(reopened(d));
            QVERIFY2(links::kind(x) == k, qPrintable(links::title(k)));
            if (k == LinkKind::Timer || k == LinkKind::Element) { const auto m = textLink(x)->message(k == LinkKind::Timer ? 3 : 2); QCOMPARE(m->string(2), "Target"); QCOMPARE(m->at({1})->string(1), r.id); }
            e->applySelected("Live text", [](ProElement &x) { setTextLink(x, std::nullopt); }); e->commit();
            QVERIFY(!textLink(mainOf(reopened(d))));
            ++n;
        }
        QCOMPARE(n, 18);
        WireMessage odd; odd.setString(99, "future"); QVERIFY(!links::kind(odd));
    }
    void mixedSelectionsStyleTheWordsOnly()
    {
        Desk d;
        auto *e = d.editor();
        e->insertShape({ProShape::Kind::Ellipse}, "Circle"); e->commit();
        const auto circle = e->elements().last();
        e->select({circle.id(), e->elements()[0].id()}); QCOMPARE(e->styles().size(), 1);
        e->style("Text size", [](TextStyle &s) { letters::setSize(s, 50); }); e->commit();
        for (const auto &s : e->styles()) QCOMPARE(s.character.size, 50);
        QVERIFY(*element(d.slide(), circle.id()) == circle);
        // A box that grows with its text follows a bigger size.
        e->select({e->elements()[0].id()});
        e->applySelected("Grow", [](ProElement &x) { x.setTextScaling(ProElement::Scaling::Container); settle(x); });
        const double h = e->elements()[0].frame().height;
        e->style("Text size", [](TextStyle &s) { letters::setSize(s, 100); });
        QVERIFY(e->elements()[0].frame().height > h * 1.8);
    }
    void resizingScalesEverything()
    {
        Desk d;
        d.doc->edit("Size", [](ProPresentation &p) { slidetools::eachSlide(p, [](ProSlide &s) { slidetools::resize(s, {960, 540}, true); }); });
        const auto p = reopened(d);
        QVERIFY(p.cues[0].slide()->size() == ProSize(960, 540)); QVERIFY(mainOf(p).frame() == ProRect(80, 170, 800, 150)); QCOMPARE(RichText::styled(mainOf(p)).styleAt(0).character.size, 48);
        QCOMPARE(p.cues[1].slide()->size().width, 960); QCOMPARE(d.changes(), 1);
    }
    void stylesArePastedWithoutWords()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e); Q_UNUSED(c)
        SlideEditor::copiedStyle.reset();
        e->select({e->elements()[1].id()}); QVERIFY(!commands::run(QStringLiteral("Paste style"), e));
        QVERIFY(commands::run(QStringLiteral("Copy style"), e));
        const auto to = e->elements()[0];
        e->select({to.id()}); QVERIFY(commands::run(QStringLiteral("Paste style"), e));
        const auto x = *element(d.slide(), to.id());
        QCOMPARE(RichText::plain(x), RichText::plain(to)); QCOMPARE(RichText::styled(x).styleAt(0).character.size, 48); QVERIFY(x.frame() == to.frame()); QCOMPARE(x.name(), "Main");
        SlideEditor::copiedStyle.reset();
    }
    /// Files of the Mac app and of ProPresenter: opening every slide in the editor changes nothing, and one change touches one object.
    void filesStayWhole()
    {
        for (const char *name : {"amvon-test.pro", "test-after-propresenter.pro", "test-ours.pro"}) {
            QFile f(tests::sample(QLatin1String(name))); QVERIFY(f.open(QIODevice::ReadOnly));
            const auto bytes = f.readAll();
            const auto p = ProPresentation::parse(bytes); QVERIFY2(p, name);
            Desk d(1);
            d.doc->edit("Sample", [&](ProPresentation &x) { x = *p; });
            auto *e = d.editor();
            const auto all = e->slides();
            for (const auto &s : all) { e->show(s.id); auto *c = d.canvas(e, {400, 300}); c->snapshot(1); for (const auto &o : s.slide.elements()) if (isTextBox(o)) { e->beginTyping(o.id()); e->endTyping(); } }
            QCOMPARE(d.doc->content().encoded(), bytes);
            for (const auto &s : all) {
                if (s.slide.elements().isEmpty()) continue;
                e->show(s.id);
                const auto was = *e->host->slide(s.id);
                const auto o = was.elements().first();
                e->select({o.id()});
                e->applySelected("Opacity", [](ProElement &x) { x.setOpacity(0.5); }, true); e->commit();
                auto back = *e->host->slide(s.id);
                editElement(back, o.id(), [&](ProElement &x) { x.setOpacity(o.opacity()); });
                QVERIFY2(back.raw.encoded() == was.raw.encoded(), name);
            }
        }
    }
};
AMVON_TEST(PropertyTests)
#include "PropertyTests.moc"
