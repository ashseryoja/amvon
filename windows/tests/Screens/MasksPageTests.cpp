#include "Room.h"

using namespace amvon;
using namespace amvon::tests;
using maskart::Shape;

class MasksPageTests : public QObject {
    Q_OBJECT
private slots:
    void openingKeepsItsShapeWhenResized()
    {
        const ProSize all{1920, 1080};
        auto e = maskart::opening(Shape::Rectangle, {100, 100, 400, 400}, all);
        maskart::resize(e, {0, 0, 1920, 1080}, all);
        double least = 9, most = -9;
        for (const auto &p : e.path()) { least = qMin(least, p.x); most = qMax(most, p.x); }
        QVERIFY(near(least, -1, 1e-6) && near(most, 2, 1e-6));
        QCOMPARE(maskart::openingShape(e), Shape::Rectangle);
    }
    void addsAndNamesMasks()
    {
        Room r;
        auto *p = r.model.masks();
        QVERIFY(p->mask().isEmpty());
        p->addRound();
        p->addEmpty();
        p->addEmpty();
        QCOMPARE(r.ws.masks.items().size(), 3);
        QCOMPARE(p->mask()["name"].toString(), "Mask 2");
        QVERIFY(p->mask()["isEmpty"].toBool());
        p->rename("Frame");
        QCOMPARE(r.ws.masks.items()[2].name, "Frame");
        p->duplicate(p->mask()["id"].toString());
        QCOMPARE(p->mask()["name"].toString(), "Frame copy");
        r.model.remove("mask", p->mask()["id"].toString());
        QCOMPARE(r.ws.masks.items().size(), 3);
        QVERIFY(!p->mask().isEmpty()); // another one is open
        QVERIFY(r.titles("newMask").size() > 2);
        QVERIFY(r.pick("newMask", r.titles("newMask").last()));
        QVERIFY(!p->mask()["isEmpty"].toBool());
    }
    void isUsedOnScreensOfTheLiveLook()
    {
        Room r;
        auto *p = r.model.masks();
        p->addRound();
        const auto id = r.place.screen();
        QVERIFY(!p->screens()->at(0)["on"].toBool());
        p->use(text(id), true); r.settle();
        QCOMPARE(r.shownOn(id).mask, r.ws.masks.items()[0].id);
        QVERIFY(p->screens()->at(0)["on"].toBool() && p->masks()->at(0)["used"].toBool());
        p->use(text(id), false);
        QVERIFY(!r.shownOn(id).mask);
    }
    void partsAreEditedInTheSlide()
    {
        Room r;
        auto *p = r.model.masks();
        p->addEmpty();
        const auto covers = r.model.menus.entries("newPart", {});
        QCOMPARE(covers.size(), 12); // two headings with four shapes, a line and a picture
        covers[1].run();
        QCOMPARE(p->part()["kind"].toString(), "Cover");
        p->put("softEdge", 0.2);
        p->put("opacity", 0.5);
        p->put("turn", 30);
        p->put("shape", int(Shape::Ellipse));
        p->movePart(p->part()["id"].toString(), QRectF(10, 20, 300, 200));
        auto e = maskart::slide(r.ws.masks.items()[0]).elements()[0];
        QCOMPARE(e.frame(), (ProRect{10, 20, 300, 200}));
        QCOMPARE(maskart::coverShape(e), Shape::Ellipse);
        QVERIFY(near(e.opacity(), 0.5, 1e-6) && near(e.rotation(), 30, 1e-6) && near(feather(e).radius, 0.2, 1e-6));
        p->put("softEdge", 0);
        QVERIFY(!feather(maskart::slide(r.ws.masks.items()[0]).elements()[0]).isEnabled);
        covers[6].run();
        QCOMPARE(p->part()["kind"].toString(), "Opening");
        QCOMPARE(column(p->parts(), "name").size(), 2);
        QVERIFY(p->part()["isLast"].toBool());
        p->shift(-1);
        QVERIFY(p->part()["isFirst"].toBool());
        p->coverAll();
        QCOMPARE(p->part()["width"].toDouble(), p->mask()["width"].toDouble());
        p->removePart(p->part()["id"].toString());
        QVERIFY(p->part().isEmpty());
        QCOMPARE(p->boxes()->count(), 1);
    }
    void picturesAreAddedOrRefused()
    {
        Room r;
        auto *p = r.model.masks();
        p->addEmpty();
        QImage i(64, 32, QImage::Format_ARGB32);
        i.fill(Qt::transparent);
        const QString good = r.place.folder.path() + "/frame.png", bad = r.place.folder.path() + "/bad.png";
        QVERIFY(i.save(good));
        files::write(bad, "no picture");
        p->addPicture(QUrl::fromLocalFile(good));
        QCOMPARE(p->part()["kind"].toString(), "Picture");
        QVERIFY(near(p->part()["width"].toDouble() / p->part()["height"].toDouble(), 2, 0.01));
        QSignalSpy failed(p, &setup::MasksPage::failed);
        p->addPicture(QUrl::fromLocalFile(bad));
        QCOMPARE(failed.size(), 1);
        QCOMPARE(p->boxes()->count(), 1);
    }
};
AMVON_TEST(MasksPageTests)
#include "MasksPageTests.moc"
