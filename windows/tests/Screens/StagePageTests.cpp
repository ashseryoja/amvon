#include "Room.h"
#include "Render/LiveValues.h"
#include <cmath>

using namespace amvon;
using namespace amvon::tests;

class StagePageTests : public QObject {
    Q_OBJECT
private slots:
    void assigningALayout()
    {
        Room r;
        const auto id = r.place.screen(true);
        auto *p = r.model.stage();
        QCOMPARE(StageValues::layout(id, r.ws).name, "Now and next");
        p->choose(p->layouts()->at(2)["id"].toString());
        QVERIFY(!p->screens()->at(0)["on"].toBool());
        p->assign(text(id));
        QCOMPARE(StageValues::layout(id, r.ws), r.ws.stageLayouts.items()[2]);
        QVERIFY(p->screens()->at(0)["on"].toBool());
        QCOMPARE(p->layouts()->at(2)["shownOn"].toString(), r.ws.screens.find(id)->name);
        QVERIFY(p->layouts()->at(0)["shownOn"].toString().isEmpty());
    }
    void layoutsAreAddedMovedAndDeleted()
    {
        Room r;
        auto *p = r.model.stage();
        r.ws.screens.edit([](auto &l) { for (auto &s : l) if (s.isStage) s.size = {1280, 720}; });
        QVERIFY(r.pick("newLayout", "Empty"));
        QCOMPARE(p->layout()["width"].toDouble(), 1280.0); // as large as the stage screen
        QVERIFY(r.pick("newLayout", "Speaker"));
        QCOMPARE(p->layout()["name"].toString(), "Speaker 2");
        const auto id = p->layout()["id"].toString();
        QVERIFY(!r.pick("layout", "Move down", id));
        QVERIFY(r.pick("layout", "Move up", id));
        QCOMPARE(text(r.ws.stageLayouts.items()[3].id), id);
        QVERIFY(r.pick("layout", "Duplicate", id));
        QCOMPARE(p->layout()["name"].toString(), "Speaker 2 copy");
        const auto all = r.ws.stageLayouts.items();
        for (const auto &a : all[3].boxes) for (const auto &b : all[4].boxes) QVERIFY(a.id != b.id); // the copy stands behind it
        for (const auto &l : all) r.model.remove("layout", text(l.id));
        QVERIFY(p->layout().isEmpty());
        p->addBuiltIn();
        QCOMPARE(p->layouts()->count(), 3);
    }
    void boxesShowEverythingThereIs()
    {
        Room r;
        TimerSpec t;
        t.name = "Sermon";
        r.ws.timers.set({t});
        auto *p = r.model.stage();
        QVERIFY(r.pick("newLayout", "Empty"));
        const auto all = r.titles("newBox");
        QVERIFY(all.contains("Timer: Sermon") && all.contains("Chord chart") && all.contains("Video time left") && all.contains("Typed text") && all.contains("Screen: " + r.screen(0).name));
        for (const auto &x : all) QVERIFY(r.pick("newBox", x));
        QCOMPARE(p->boxes()->count(), all.size());
        QVERIFY(p->box()["isTyped"].toBool());
        p->putBox("text", "Welcome");
        QCOMPARE(p->box()["title"].toString(), "Text: Welcome");
        QVERIFY(r.pick("boxContent", "Clock"));
        QCOMPARE(r.ticked("boxContent"), "Clock");
        QCOMPARE(r.ws.stageLayouts.items().last().boxes.last().content.type, StageLayoutSpec::Content::Type::Clock);
        QVERIFY(!r.titles("newBox").contains("Stage message")); // removed from Amvon, see SPEC 11а
    }
    void boxesAreEdited()
    {
        Room r;
        auto *p = r.model.stage();
        p->chooseBox(p->boxes()->at(1)["id"].toString());
        const auto id = p->box()["id"].toString();
        p->moveBox(id, QRectF(5, 6, 700, 80));
        p->putBox("color", QColor(255, 0, 0));
        p->putBox("alignment", 1);
        const auto now = [&] { for (const auto &b : r.ws.stageLayouts.items()[0].boxes) if (text(b.id) == id) return b; return StageLayoutSpec::Box(); };
        QCOMPARE(now().frame, (ProRect{5, 6, 700, 80}));
        QCOMPARE(now().color, ProColor(1, 0, 0));
        QCOMPARE(now().alignment, 1);
        const auto n = p->boxes()->count();
        p->shiftBox(-1);
        QCOMPARE(text(r.ws.stageLayouts.items()[0].boxes[0].id), id);
        QVERIFY(p->box()["isFirst"].toBool());
        p->duplicateBox();
        QCOMPARE(p->boxes()->count(), n + 1);
        QVERIFY(p->box()["id"].toString() != id);
        QCOMPARE(p->box()["x"].toDouble(), 45.0);
        p->removeBox(p->box()["id"].toString());
        QCOMPARE(p->boxes()->count(), n);
        QVERIFY(p->box().isEmpty());
    }
    void sizesKeepTheirLimits()
    {
        Room r;
        auto *p = r.model.stage();
        p->chooseBox(p->boxes()->at(0)["id"].toString());
        const auto now = [&] { return r.ws.stageLayouts.items()[0].boxes[0]; };
        p->setFit({{"size", 60}});
        QVERIFY(!now().fitsText && now().size == 60);
        p->setFit({{"fills", true}});
        p->setFit({{"largest", 90}});
        p->setFit({{"smallest", 120}}); // pushes the other limit
        QCOMPARE(p->box()["fit"].toMap()["largest"].toDouble(), 120.0);
        QCOMPARE(now().smallest, 120.0);
        p->setFit({{"largest", QVariant()}});
        QVERIFY(p->box()["fit"].toMap()["largest"].isNull());
        QCOMPARE(now().growsText, true);
        p->setFit({{"smallest", QVariant()}});
        QVERIFY(!now().smallest);
        // What the page writes is what it reads.
        for (const auto &b : r.ws.stageLayouts.items()[0].boxes) { auto c = b; setup::putFit(c, setup::fitOf(b)); QCOMPARE(c, b); }
    }
    void theLayoutHasASizeAndAColour()
    {
        Room r;
        auto *p = r.model.stage();
        p->put("name", "Band");
        p->put("width", 3);
        p->put("height", 720);
        p->put("background", QColor(0, 0, 255));
        const auto l = r.ws.stageLayouts.items()[0];
        QCOMPARE(l.name, "Band");
        QCOMPARE(l.size, (ProSize{16, 720}));
        QCOMPARE(l.background, ProColor(0, 0, 1));
    }
    void emptyBoxesSayWhatTheyAreFor()
    {
        Room r;
        auto *p = r.model.stage();
        const auto note = [&](const QString &name) { for (int i = 0; i < p->boxes()->count(); ++i) if (p->boxes()->at(i)["name"].toString() == name) return p->boxes()->at(i)["note"].toString(); return QString("missing"); };
        QCOMPARE(note("Words now"), "Words now");
        p->setProperty("active", true);
        auto *d = r.context.documents()->document(song(r.ws));
        r.context.commands()->show(d->sequence()[0].cue.id(), d);
        QTRY_COMPARE_WITH_TIMEOUT(note("Words now"), QString(), 2000);
    }
};
AMVON_TEST(StagePageTests)
#include "StagePageTests.moc"
