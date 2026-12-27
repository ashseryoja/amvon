#include "Page.h"
#include "EditorUI/Inspector.h"
#include "EditorUI/Themes.h"
#include <QImage>
#include <QSettings>

/// The page “Edit” and everything beside its canvas, driven with mouse and keyboard.
class PagesTests : public QObject {
    Q_OBJECT
    struct Edit {
        Desk d;
        QVariantMap none;
        std::unique_ptr<Page> p;
        SlideEditor *e = nullptr;
        Inspector *sheet = nullptr;
        explicit Edit(int slides = 3, const std::function<void(ProSlide &, Desk &)> &change = {}, const QSize &size = {1280, 760}) : d(slides)
        {
            if (change) {
                d.doc->edit("Fill", [&](ProPresentation &x) { auto s = *x.cues[0].slide(); change(s, d); x.cues[0].setSlide(s); });
                d.start = d.steps();
            }
            p = std::make_unique<Page>(QStringLiteral("EditMode"), none, size);
            if (!p->page) return;
            e = p->page->property("editor").value<SlideEditor *>();
            sheet = p->part<Inspector>();
            if (!e) return;
            e->board.read = [this]() -> const QMimeData * { return d.board.get(); };
            e->board.write = [this](QMimeData *m) { d.board.reset(m); };
        }
        QString id(int i) const { return e->elements()[i].id(); }
        void select(const QList<int> &l) { QSet<QString> s; for (int i : l) s.insert(id(i)); e->select(s); p->settle(); }
    };
    /// One object of every kind.
    static void everything(ProSlide &s, Desk &d)
    {
        QImage i(320, 200, QImage::Format_RGB32);
        i.fill(QColor(200, 90, 40));
        const QString path = d.dir.filePath(QStringLiteral("colour.png"));
        i.save(path);
        auto l = s.elements();
        auto shape = solidShape({200, 100, 300, 200});
        auto star = makeShape(QStringLiteral("Star"), {1400, 100, 200, 200});
        auto points = amvon::shape(star); points.kind = ProShape::Kind::Star; setShape(star, points);
        auto picture = makeShape(QStringLiteral("Picture"), {700, 60, 320, 200});
        fillWith(picture, ProMedia(QUrl::fromLocalFile(path), ProMedia::Content::Image, {320, 200}));
        auto lost = makeShape(QStringLiteral("Lost"), {1100, 60, 200, 200});
        fillWith(lost, ProMedia(QUrl::fromLocalFile(d.dir.filePath(QStringLiteral("gone.png"))), ProMedia::Content::Image, {320, 200}));
        s.setElements(l + QList<ProElement>{shape, star, picture, lost});
    }
private slots:
    void init() { QSettings().clear(); }
    void opensWithoutADocument()
    {
        Desk d;
        d.context.documents()->setCurrent(nullptr);
        Page p(QStringLiteral("EditMode"));
        QVERIFY(p.page);
        QVERIFY(p.says(QStringLiteral("No presentation open")));
        NO_COMPLAINTS(p);
        p.picture(QStringLiteral("edit-empty"));
        QVERIFY(p.click(QStringLiteral("Go to Show")));
        QCOMPARE(d.context.ui()->mode(), QStringLiteral("show"));
        d.context.documents()->setCurrent(d.doc);
        p.settle();
        QVERIFY(p.has(QStringLiteral("Slide 1")));
        NO_COMPLAINTS(p);
    }
    void everyInspectorOpens_data()
    {
        QTest::addColumn<QString>("tab"); QTest::addColumn<QList<int>>("chosen"); QTest::addColumn<int>("width");
        for (const int w : {292, 270, 420}) for (const auto &[name, tab, l] : QList<std::tuple<QByteArray, QString, QList<int>>>{{"slide", "slide", {}}, {"builds", "build", {}}, {"text", "text", {0}}, {"text-many", "text", {0, 1, 2}}, {"shape", "shape", {2}}, {"star", "shape", {3}}, {"media", "shape", {4}}, {"lost", "shape", {5}}, {"many", "shape", {0, 2, 4}}, {"object-builds", "build", {2}}})
            if (w == 292 || w == 270 || name == "text") QTest::newRow(name + (w == 292 ? QByteArray() : "-" + QByteArray::number(w))) << tab << l << w;
    }
    void everyInspectorOpens()
    {
        QFETCH(QString, tab); QFETCH(QList<int>, chosen); QFETCH(int, width);
        QSettings s;
        s.setValue(QStringLiteral("editor/inspectorWidth"), width);
        for (const char *g : {"Spacing and margins", "Lines", "Scrolling", "Live text", "Shape", "Soft edge", "Visibility", "Size of all slides", "Default transition"}) s.setValue(QStringLiteral("editor/more/") + QLatin1String(g), true);
        s.setValue(QStringLiteral("editor/objectsHeight"), 120);
        Edit x(3, everything, {1280, 2400});
        QVERIFY(x.e);
        // Switches on, so that what they unfold is there too.
        x.e->apply("Everything", [&](ProSlide &slide) {
            auto l = slide.elements();
            for (int i : {0, 2}) {
                auto &e = l[i];
                e.setShadow(ProShadow()); e.setShadowEnabled(true);
                e.setStrokeEnabled(true);
            }
            slide.setElements(l);
        });
        x.e->commit();
        x.select(chosen);
        x.sheet->setTab(tab);
        x.p->settle();
        if (tab == "text" && chosen.size() == 1) for (const char *k : {"letterOutline", "textShadowOn", "barOn", "list", "scrollOn", "scrollRepeats"}) x.sheet->set(QLatin1String(k), true);
        if (tab == "shape" && chosen == QList{2}) { x.sheet->set("softOn", true); x.sheet->set("conditions", QVariantMap{{"add", 2}}); x.sheet->set("conditions", QVariantMap{{"add", 0}, {"id", x.id(0)}, {"name", "Main"}}); }
        if (tab == "build" && !chosen.isEmpty()) { x.sheet->set("appear", true); x.sheet->set("disappear", true); }
        x.p->settle(); x.p->settle();
        x.p->picture(QStringLiteral("i-") + QString::fromLatin1(QTest::currentDataTag()));
        NO_COMPLAINTS(*x.p);
    }
};
AMVON_TEST(PagesTests)
#include "PagesTests.moc"
