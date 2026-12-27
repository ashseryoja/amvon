#include "Desk.h"
#include "EditorUI/Inspector.h"
#include "EditorUI/QuickStyle.h"
#include "Render/ElementStyle.h"
#include "Render/SlideRenderer.h"

/// The panels at the right, by the names their controls use: each value goes into the file, is read back from its bytes, is one step to take back, and leaves everything else as it was.
class InspectorTests : public QObject {
    Q_OBJECT
    static ProPresentation reopened(const Desk &d) { return *ProPresentation::parse(d.doc->content().encoded()); }
    struct One { const char *key; QVariant value; std::function<void(SlideEditor *)> before = {}; std::optional<QVariant> shows = {}; }; // `shows`: what the panel says afterwards, where that is not the value itself; empty is not compared
    static bool same(const QVariant &a, const QVariant &b)
    {
        if (a.typeId() == QMetaType::QColor || b.typeId() == QMetaType::QColor) return a.value<QColor>().rgba() == b.value<QColor>().rgba();
        // Of a map only what was set is compared.
        if (b.typeId() == QMetaType::QVariantMap) { const auto x = a.toMap(), y = b.toMap(); return std::all_of(y.keyBegin(), y.keyEnd(), [&](const QString &k) { return x.contains(k) && same(x[k], y[k]); }); }
        bool x = false, y = false;
        const double p = a.toDouble(&x), q = b.toDouble(&y);
        return x && y ? qAbs(p - q) < 1e-4 : a == b;
    }
    static void check(const QList<One> &list, bool keepsWords) { for (const auto &one : list) checkOne(one, keepsWords); }
    static void checkOne(const One &one, bool keepsWords)
    {
        {
            Desk d(1);
            auto *e = d.editor();
            e->select({e->elements()[0].id()});
            if (one.before) { one.before(e); e->commit(); }
            const auto before = d.doc->content();
            const auto was = before.cues[0].slide()->elements();
            const int steps = d.changes();
            Inspector sheet; sheet.setEditor(e);
            sheet.set(QLatin1String(one.key), one.value); e->commit();
            QVERIFY2(d.changes() == steps + 1, one.key);
            const auto p = reopened(d);
            const auto now = p.cues[0].slide()->elements();
            QCOMPARE(p.cues[0].raw.string(88), "future cue"); QCOMPARE(p.cues[0].slide()->raw.string(77), "future slide"); QCOMPARE(now[0].raw.string(66), "future element");
            QVERIFY2(now[1] == was[1], one.key); QCOMPARE(RichText::plain(now[0]), RichText::plain(was[0]));
            if (keepsWords) QVERIFY2(now[0].rtf() == was[0].rtf(), one.key);
            // Read by a program that opens the file afresh.
            Desk fresh(1);
            fresh.doc->edit("Open", [&](ProPresentation &x) { x = p; });
            auto *o = fresh.editor(); o->select({o->elements()[0].id()});
            Inspector other; other.setEditor(o);
            const auto shown = other.value(QLatin1String(one.key));
            if (!one.shows || one.shows->isValid()) QVERIFY2(same(shown, one.shows.value_or(one.value)), qPrintable(QStringLiteral("%1 shows %2").arg(QLatin1String(one.key), QDebug::toString(shown))));
            d.doc->undo(); QVERIFY2(d.doc->content() == before, one.key);
        }
    }
    static QVariantMap map(std::initializer_list<std::pair<QString, QVariant>> l) { return QVariantMap(l); }
private slots:
    void everyLetterValue()
    {
        const QColor teal = QColor::fromRgbF(0.2f, 0.4f, 0.6f);
        const auto outlined = [](SlideEditor *e) { e->style("Outline", [](TextStyle &x) { x.character.strokeWidth = -3; x.character.strokeColor = ProColor::black(); }); };
        const auto shaded = [](SlideEditor *e) { e->applySelected("Shadow", [](ProElement &x) { x.setTextShadow(ProShadow()); x.setTextShadowEnabled(true); }); };
        const auto graded = [](SlideEditor *e) { Inspector i; i.setEditor(e); i.set("letterFill", "gradient"); };
        const auto listed = [](SlideEditor *e) { Inspector i; i.setEditor(e); i.set("list", true); };
        check({
            {"family", "Georgia"}, {"bold", true}, {"italic", true}, {"underline", true}, {"strike", true}, {"caps", 3}, {"letterSize", 120},
            {"fit", map({{"size", 72}}), {}, map({{"size", 72}, {"fills", false}, {"isEven", true}})}, {"fit", map({{"fills", true}})},
            {"letterColor", teal}, {"letterFill", "gradient"}, {"letterFill", "cutOut"}, {"letterFill", "color", graded},
            {"letterGradient", map({{"angle", 45}}), graded}, {"gradientAcross", true, graded},
            {"align", int(ProElement::Alignment::Right)}, {"valign", int(ProElement::VerticalAlignment::Bottom)}, {"lineHeight", 0.85}, {"lineGap", 6}, {"kern", 4}, {"paragraphGap", 12},
            {"letterOutline", true}, {"letterOutlineColor", teal, outlined}, {"letterOutlineWidth", 7, outlined}, {"letterOutlineOnly", true, outlined},
            {"textShadowOn", true}, {"textShadow", map({{"offset", 9}, {"blur", 12}, {"angle", 200}, {"opacity", 0.4}}), shaded},
            {"list", true, {}, map({{"kind", 4}})}, {"list", map({{"kind", 7}, {"start", 4}}), listed, map({{"kind", 7}, {"after", "."}, {"start", 4}})}, {"list", map({{"before", "("}, {"after", ")"}}), [listed](SlideEditor *e) { listed(e); Inspector i; i.setEditor(e); i.set("list", QVariantMap{{"kind", 8}}); }},
        }, false);
    }
    void everyBoxValue()
    {
        const QColor red(255, 0, 0, 128);
        const auto graded = [](SlideEditor *e) { Inspector i; i.setEditor(e); i.set("fillKind", "gradient"); };
        const auto pictured = [](SlideEditor *e) { e->applySelected("Media", [](ProElement &x) { x.setFillEnabled(true); fillWith(x, ProMedia(QUrl::fromLocalFile("/tmp/none/picture.jpg"), ProMedia::Content::Image)); }); };
        const auto shaded = [](SlideEditor *e) { e->applySelected("Shadow", [](ProElement &x) { x.setShadow(ProShadow()); x.setShadowEnabled(true); }); };
        const auto linked = [](SlideEditor *e) { e->applySelected("Link", [](ProElement &x) { setTextLink(x, links::make(LinkKind::Clock, std::nullopt)); }); };
        const auto watched = [](SlideEditor *e) { Inspector i; i.setEditor(e); i.set("conditions", QVariantMap{{"add", int(ProVisibility::Condition::Kind::Video)}}); };
        check({
            {"name", "Words"}, {"locked", true}, {"hidden", true}, {"x", 10.5}, {"y", 20}, {"w", 300}, {"h", 400}, {"angle", 33}, {"angle", -30, {}, 330}, {"mirrorX", true}, {"mirrorY", true}, {"keeps", true}, {"opacity", 0.4},
            {"fillOn", true}, {"fillKind", "color"}, {"fillKind", "gradient"}, {"fillColor", red}, {"fillGradient", map({{"angle", 45}}), graded}, {"fillGradient", map({{"kind", 1}}), graded},
            {"mediaScaling", int(PictureScaling::Stretch), pictured}, {"mediaAlignment", 3, pictured}, {"mediaBlurs", true, pictured}, {"mediaMirrorX", true, pictured}, {"mediaMirrorY", true, pictured}, {"mediaCrops", true, pictured}, {"cropLeft", 0.2, pictured}, {"cropBottom", 0.3, pictured},
            {"outlineOn", true}, {"outlineColor", red}, {"outlineWidth", 7}, {"outlineStyle", 2}, {"shadowOn", true}, {"shadow", map({{"offset", 9}, {"blur", 12}, {"angle", 200}, {"opacity", 0.4}}), shaded},
            {"softOn", true}, {"softStyle", int(ProFeather::Style::Outside)}, {"softness", 0.35},
            {"conditions", map({{"add", int(ProVisibility::Condition::Kind::Audio)}}), {}, QVariant()}, {"conditionMode", int(ProVisibility::Mode::Any), watched},
            {"grows", true}, {"marginLeft", 12}, {"marginRight", 13}, {"marginTop", 14}, {"marginBottom", 15},
            {"lineBreaks", int(ProElement::LineTransform::ReplaceReturns)}, {"lineDelimiter", " / "}, {"barOn", true}, {"scrollOn", true}, {"scrollDirection", int(ProScroller::Direction::Up)}, {"scrollRate", 0.8}, {"scrollRepeats", true}, {"scrollGap", 0.4}, {"scrollOutside", true}, {"scrollFadeIn", 0.2}, {"scrollFadeOut", 0.3},
            {"link", map({{"kind", int(LinkKind::Clock)}}), {}, map({{"kind", int(LinkKind::Clock)}, {"title", links::title(LinkKind::Clock)}})}, {"link", map({{"date", 2}, {"time", 1}, {"is24", true}}), linked},
        }, true);
    }
    void conditionsAreAddedChangedAndRemoved()
    {
        using C = ProVisibility::Condition;
        Desk d(1);
        auto *e = d.editor(); const auto id = e->elements()[0].id(), other = e->elements()[1].id();
        e->select({id});
        Inspector sheet; sheet.setEditor(e);
        sheet.set("conditions", QVariantMap{{"add", int(C::Kind::Element)}, {"id", other}, {"name", "Translation"}}); sheet.set("conditions", QVariantMap{{"add", int(C::Kind::Timer)}, {"id", "none"}, {"name", "Gone"}}); e->commit();
        auto l = sheet.value("conditions").toList();
        QCOMPARE(l.size(), 2); QCOMPARE(l[0].toMap()["name"].toString(), "Translation"); QCOMPARE(l[1].toMap()["name"].toString(), "Gone (not found)");
        sheet.set("conditions", QVariantMap{{"row", 0}, {"on", false}}); e->commit();
        QVERIFY(!visibility(reopened(d).cues[0].slide()->elements()[0])->conditions[0].on);
        for (int i = 0; i < 2; ++i) sheet.set("conditions", QVariantMap{{"row", 0}, {"remove", true}});
        e->commit(); QVERIFY(!visibility(reopened(d).cues[0].slide()->elements()[0])); QCOMPARE(sheet.value("visibilitySummary").toString(), "Always");
    }
    void storedFieldsFollowTheText()
    {
        // ProPresenter keeps the look of the first letters beside the text as well.
        Desk d(1);
        auto *e = d.editor(); e->select({e->elements()[0].id()});
        e->style("Look", [](TextStyle &x) { letters::setSize(x, 77); x.character.color = ProColor(0, 1, 0); }); e->style("Alignment", [](TextStyle &x) { x.paragraph.alignment = ProElement::Alignment::Left; }, true); e->commit();
        const auto x = reopened(d).cues[0].slide()->elements()[0];
        QCOMPARE(x.fontSize(), 77); QVERIFY(x.alignment().value_or(ProElement::Alignment::Left) == ProElement::Alignment::Left); QVERIFY(x.textColor() && x.textColor()->color() == QColor(0, 255, 0));
    }
    void buildsKeepTheirOrder()
    {
        Desk d(1);
        auto *e = d.editor(); const auto a = e->elements()[0].id(), b = e->elements()[1].id();
        Inspector sheet; sheet.setEditor(e);
        e->select({a, b}); sheet.set("appear", true);
        e->select({a}); sheet.set("disappear", true); sheet.set("appearTransition", QVariantMap{{"kind", int(Transition::Kind::Zoom)}, {"duration", 1.5}}); sheet.set("appearStart", int(ProBuild::Start::AfterPrevious)); sheet.set("appearDelay", 0.7); e->commit();
        auto s = *reopened(d).cues[0].slide();
        const auto in = buildIn(s.elements()[0]), next = buildIn(s.elements()[1]), out = buildOut(s.elements()[0]);
        QVERIFY(in && next && out);
        QVERIFY(in->transition.kind == Transition::Kind::Zoom && in->transition.duration == 1.5 && in->start == ProBuild::Start::AfterPrevious && qAbs(in->delay - 0.7) < 1e-9);
        QCOMPARE(buildOrder(s).size(), 3); QCOMPARE(buildOrder(s).last(), out->id);
        sheet.moveStep(out->id, in->id);
        const auto steps = editor::builds::steps(d.slide());
        QCOMPARE(steps.size(), 3); QVERIFY(buildOrder(d.slide()).indexOf(out->id) < buildOrder(d.slide()).indexOf(in->id));
        // The slide keeps its own list of the order, also when one goes.
        sheet.set("appear", false); s = *reopened(d).cues[0].slide();
        QVERIFY(!buildIn(s.elements()[0])); QCOMPARE(buildOrder(s).size(), 2); QVERIFY(!buildOrder(s).contains(in->id));
        d.doc->undo(); QCOMPARE(buildOrder(d.slide()).size(), 3);
    }
    void slideValues()
    {
        Desk d(2);
        auto *e = d.editor();
        Inspector sheet; sheet.setEditor(e);
        sheet.set("backgroundOn", false); e->commit(); sheet.set("background", QColor::fromRgbF(0.5f, 0.25f, 0.75f)); e->commit();
        auto p = reopened(d); QVERIFY(!p.cues[0].slide()->drawsBackground()); QCOMPARE(p.cues[0].slide()->background().color().rgb(), QColor::fromRgbF(0.5f, 0.25f, 0.75f).rgb()); QVERIFY(p.cues[1].slide()->drawsBackground());
        sheet.set("backgroundEverywhere"); p = reopened(d); QVERIFY(!p.cues[1].slide()->drawsBackground()); QCOMPARE(p.cues[1].raw.string(88), "future cue");
        sheet.set("transition", QVariantMap{{"kind", int(Transition::Kind::SlideUp)}, {"duration", 0.8}}); e->commit();
        const Transition up{Transition::Kind::SlideUp, 0.8};
        QVERIFY(transition(*reopened(d).cues[0].slide()) == up); QVERIFY(!transition(*reopened(d).cues[1].slide()));
        sheet.set("transition", QVariantMap{{"inherit", true}}); e->commit(); QVERIFY(!transition(*reopened(d).cues[0].slide()));
        sheet.set("defaultTransition", QVariantMap{{"kind", int(Transition::Kind::Dissolve)}, {"duration", 2}}); QVERIFY(transition(reopened(d)) == Transition(Transition::Kind::Dissolve, 2));
        QVERIFY(sheet.value("transition").toMap()["inherited"].toBool()); QCOMPARE(sheet.value("transition").toMap()["duration"].toDouble(), 2.0);
        sheet.set("defaultTransition", QVariantMap{{"inherit", true}}); QVERIFY(!transition(reopened(d)));
        sheet.set("scales", false); sheet.set("width", 1280);
        p = reopened(d); QVERIFY(p.cues[1].slide()->size() == ProSize(1280, 1080)); QVERIFY(p.cues[0].slide()->elements()[0].frame() == ProRect(160, 340, 1600, 300));
        QVERIFY(sheet.value("isOwnSize").toBool()); sheet.set("size", 0); QCOMPARE(sheet.value("sizeTitle").toString(), "HD");
    }
    void notesKeepTheirStyles()
    {
        Desk d(2);
        auto *e = d.editor();
        TextStyle loud, soft;
        loud.character.font = "Georgia-Bold"; loud.character.size = 30; soft.character.font = "Georgia"; soft.character.size = 20;
        RichText t("Loud here", loud); t.append(RichText(" and soft", soft));
        e->apply("Notes", [&](ProSlide &s) { s.setNotesRTF(t.rtf()); }); e->commit();
        Inspector sheet; sheet.setEditor(e);
        sheet.writeNotes("Loud here! and soft", e->slideID()); sheet.writeNotes("Loud here! and soft again", e->slideID());
        const auto now = RichText::parse(*reopened(d).cues[0].slide()->notesRTF());
        QCOMPARE(now.text, "Loud here! and soft again"); QCOMPARE(now.styleAt(9).character.font, "Georgia-Bold"); QCOMPARE(now.styleAt(22).character.size, 20);
        // Written down late, when another slide is open already.
        const auto first = e->slideID(); e->show(d.doc->content().cues[1].id()); sheet.writeNotes("", first);
        QVERIFY(!reopened(d).cues[0].slide()->notesRTF()); QVERIFY(!reopened(d).cues[1].slide()->notesRTF());
    }
    void textFillsItsBoxBetweenLimits()
    {
        Desk d(1);
        auto *e = d.editor(); const auto id = e->elements()[0].id(); const auto before = d.doc->content();
        e->select({id});
        Inspector sheet; sheet.setEditor(e);
        sheet.set("fit", QVariantMap{{"fills", true}}); e->commit(); sheet.set("fit", QVariantMap{{"largest", 150}}); e->commit(); sheet.set("fit", QVariantMap{{"smallest", 70}}); e->commit();
        const TextFit f(d.slide().elements()[0]); QVERIFY(f.fills && f.smallest == 70 && f.largest == 150);
        for (int i = 0; i < 3; ++i) d.doc->undo();
        QVERIFY(d.doc->content() == before); e->reload();
        // Several boxes, each from its own size.
        e->select({id, e->elements()[1].id()}); sheet.set("fit", QVariantMap{{"fills", true}}); e->commit();
        const auto l = d.slide().elements(); QVERIFY(TextFit(l[0]).fills && TextFit(l[1]).fills); QCOMPARE(RichText::styled(l[1]).styleAt(0).character.size, 48);
        // A box that grows with its words follows a new size.
        e->select({id}); sheet.set("fit", QVariantMap{{"fills", false}}); sheet.set("grows", true); e->commit(); const double low = d.slide().elements()[0].frame().height;
        sheet.set("fit", QVariantMap{{"size", 160}}); e->commit(); QVERIFY(d.slide().elements()[0].frame().height > low * 1.4);
    }
    void slidesComeInBehindTheOpenOne()
    {
        Desk d(3);
        auto *e = d.editor(); auto *c = d.canvas(e); const auto before = d.doc->content();
        QList<ProCue> verses;
        for (const char *words : {"John 3:16", "John 3:17"}) { auto q = ProCue::blank({1920, 1080}); auto s = *q.slide(); s.setElements({box("Verse", QLatin1String(words), {0, 0, 900, 300})}); q.setSlide(s); q.setLabel(ProLabel(QLatin1String(words))); verses.append(q); }
        const auto clip = SlideClip::of(verses, "John 3"); QVERIFY(clip);
        d.board.reset(clip->mimeData()); key(c, Qt::Key_V, Qt::ControlModifier);
        const auto p = d.doc->content(); const auto ids = p.groups[0].cueIDs();
        QCOMPARE(ids.size(), 4); QCOMPARE(p.cue(ids[1])->label()->text, "John 3:16"); QCOMPARE(p.cue(ids[2])->label()->text, "John 3:17"); QCOMPARE(e->slideID(), ids[1]); QVERIFY(ids[1] != verses[0].id());
        d.doc->undo(); QVERIFY(d.doc->content() == before); e->reload();
        // A copied slide comes with everything on it. Objects are still pasted as objects.
        e->copySlide(d.doc->content().cues[0].id()); e->show(d.doc->content().cues[2].id()); e->pasteSlides();
        const auto last = d.doc->content().groups[1].cueIDs().last(); const auto q = *d.doc->content().cue(last);
        QCOMPARE(q.raw.string(88), "future cue"); QCOMPARE(q.slide()->elements().size(), 2); QVERIFY(last != d.doc->content().cues[0].id());
        const auto n = d.doc->content().cues.size();
        e->select({e->elements()[0].id()}); QVERIFY(e->copy()); e->paste(); e->commit(); QCOMPARE(d.doc->content().cues.size(), n); QCOMPARE(e->elements().size(), 3);
        // Where there is only one slide, the words come in as a text.
        d.board.reset(clip->mimeData()); ProSlide kept;
        auto *one = d.keep(new SlideEditor(&d.context, new SingleHost("Prop", ProSlide(ProSize(1920, 1080)), [&](const ProSlide &s) { kept = s; }), "single")); one->paste(); one->commit();
        QCOMPARE(kept.elements().size(), 1); QCOMPARE(RichText::plain(kept.elements()[0]), "John 3:16\n\nJohn 3:17");
    }
};
AMVON_TEST(InspectorTests)
#include "InspectorTests.moc"
