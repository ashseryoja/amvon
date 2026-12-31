#include "Page.h"
#include "EditorUI/Inspector.h"
#include "EditorUI/Themes.h"
#include "Render/Fields.h"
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
    /// The first one with this name: the inspector lies before the list of objects.
    static QQuickItem *first(const Page &p, const QString &name) { for (auto *i : p.visible()) if (i->width() > 0 && Page::nameOf(i) == name) return i; return nullptr; }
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
        // Nothing that belongs to the panel is left out, however narrow it is.
        static const QHash<QString, QStringList> rows{
            {"slide", {"Background", "Use on all slides", "Transition", "Theme", "Notes", "Size of all slides", "Scale objects with it", "Default transition"}},
            {"text", {"Font", "Bold", "Bigger text", "Fixed size", "Fill the box", "Text size", "Box grows with the text", "Letter colour", "Cut out", "Alignment", "Justified", "Letter outline", "Outline only", "Text shadow", "Spacing and margins", "Line height", "Left margin", "Lines", "Bar behind the lines", "List", "Scrolling", "Repeat", "Live text"}},
            {"shape", {"Position and size", "Keep proportions", "Mirror left to right", "Fill slide", "Opacity", "Fill", "Outline", "Shadow", "Shape", "Soft edge", "Visibility"}},
            {"build", {"Appear", "Disappear", "Order"}}};
        if (tab == "shape" && chosen == QList{2}) QVERIFY(x.p->has("How conditions combine"));
        if (chosen.size() < 2) for (const auto &row : rows[tab]) if (!(tab == "build" && chosen.isEmpty())) QVERIFY2(x.p->has(row) || x.p->says(row), qPrintable(row));
        NO_COMPLAINTS(*x.p);
    }
    void toolsAddObjects()
    {
        Edit x;
        const auto n = x.e->elements().size();
        QVERIFY(x.p->click(QStringLiteral("Add text")));
        QCOMPARE(x.e->elements().size(), n + 1);
        QCOMPARE(x.sheet->tab(), QStringLiteral("text"));
        QVERIFY(x.p->click(QStringLiteral("Add a shape"))); x.p->fade();
        x.p->picture(QStringLiteral("p-shapes"));
        QVERIFY(x.p->click(QStringLiteral("Star"))); x.p->fade();
        QCOMPARE(x.e->elements().size(), n + 2);
        QCOMPARE(shape(x.e->elements().last()).kind, ProShape::Kind::Star);
        QCOMPARE(x.sheet->tab(), QStringLiteral("shape"));
        QVERIFY(x.p->click(QStringLiteral("Draw with points")));
        QCOMPARE(x.e->toolName(), QStringLiteral("pen"));
        QVERIFY(x.p->says(QStringLiteral("Click for corners, drag for curves. Return finishes.")));
        QVERIFY(x.p->click(QStringLiteral("Draw with points")));
        QCOMPARE(x.e->toolName(), QStringLiteral("select"));
        NO_COMPLAINTS(*x.p);
    }
    void zoomAndHelpers()
    {
        Edit x;
        auto *c = x.p->part<CanvasItem>();
        QVERIFY(c && c->fits());
        QVERIFY(x.p->click(QStringLiteral("Zoom"))); x.p->fade();
        x.p->picture(QStringLiteral("p-zoom"));
        QVERIFY(x.p->click(QStringLiteral("100 %"))); x.p->fade();
        QCOMPARE(x.e->zoom(), 1.0);
        QVERIFY(x.p->click(QStringLiteral("Grid, guides and rulers"))); x.p->fade();
        x.p->picture(QStringLiteral("options"));
        QVERIFY(x.p->click(QStringLiteral("Grid"))); x.p->settle();
        QVERIFY(CanvasOptions::shared()->showsGrid());
        QVERIFY(x.p->write(QStringLiteral("Grid step"), QStringLiteral("40")));
        QCOMPARE(CanvasOptions::shared()->gridStep(), 40.0);
        QVERIFY(x.p->click(QStringLiteral("Add guides at the middle"))); x.p->settle();
        QCOMPARE(guides(x.d.slide()).size(), 2);
        x.p->picture(QStringLiteral("options-guides"));
        QVERIFY(x.p->click(QStringLiteral("Use on all slides")));
        QCOMPARE(guides(x.d.slide(2)).size(), 2);
        QVERIFY(x.p->click(QStringLiteral("Remove guides"))); x.p->settle();
        QVERIFY(guides(x.d.slide()).isEmpty());
        QCOMPARE(guides(x.d.slide(2)).size(), 2);
        CanvasOptions::shared()->setShowsGrid(false);
        NO_COMPLAINTS(*x.p);
    }
    void slidesAreAddedMovedAndDeleted()
    {
        Edit x;
        QVERIFY(x.p->click(QStringLiteral("Slide 2")));
        QCOMPARE(x.e->slideID(), x.d.doc->content().cues[1].id());
        QVERIFY(x.p->click(QStringLiteral("Slide 2"), Qt::RightButton)); x.p->fade();
        x.p->picture(QStringLiteral("p-slide"));
        QVERIFY(x.p->click(QStringLiteral("Duplicate slide"))); x.p->fade();
        QCOMPARE(x.e->slides().size(), 4);
        QCOMPARE(x.e->slideID(), x.e->slides()[2].id);
        QVERIFY(x.p->click(QStringLiteral("Slide 3"), Qt::RightButton)); x.p->fade();
        QVERIFY(x.p->click(QStringLiteral("Delete slide"))); x.p->fade();
        QCOMPARE(x.e->slides().size(), 3);
        QVERIFY(x.p->click(QStringLiteral("Add slide"))); x.p->settle();
        QCOMPARE(x.e->slides().size(), 4);
        QCOMPARE(x.d.changes(), 3);
        QVERIFY(x.p->click(QStringLiteral("Slide 1"), Qt::RightButton)); x.p->fade();
        QVERIFY(x.p->click(QStringLiteral("Copy slide"))); x.p->fade();
        QVERIFY(x.p->click(QStringLiteral("Slide 2"), Qt::RightButton)); x.p->fade();
        QVERIFY(x.p->click(QStringLiteral("Paste after"))); x.p->fade();
        QCOMPARE(x.e->slides().size(), 5);
        QCOMPARE(RichText::parse(x.e->slides()[2].slide.elements()[0].rtf().value_or(QByteArray())).text, QStringLiteral("Morning light\nover the hills"));
        NO_COMPLAINTS(*x.p);
    }
    void objectsAreChosenLockedHiddenAndOrdered()
    {
        Edit x(1, everything);
        const auto names = [&] { QStringList l; for (const auto &e : x.e->elements()) l.append(e.name()); return l; };
        QVERIFY(x.p->click(QStringLiteral("Star")));
        QCOMPARE(x.e->selection(), QSet<QString>{x.id(3)});
        x.p->click(x.p->centre(x.p->find(QStringLiteral("Shape"))), Qt::LeftButton, Qt::ShiftModifier); // the row, not the tab
        auto *row = [&] { QQuickItem *r = nullptr; for (auto *i : x.p->visible()) if (Page::nameOf(i) == QStringLiteral("Picture") && i->height() == 32) r = i; return r; }();
        QVERIFY(row);
        x.p->click(x.p->centre(row), Qt::LeftButton, Qt::ControlModifier);
        QVERIFY(x.e->selection().contains(x.id(4)) && x.e->selection().contains(x.id(3)));
        x.p->mouse(QEvent::MouseMove, x.p->centre(row)); x.p->settle();
        QVERIFY(x.p->click(QStringLiteral("Lock"))); x.p->settle();
        QVERIFY(x.e->elements()[4].isLocked());
        QVERIFY(x.p->has(QStringLiteral("Picture, locked")));
        x.p->mouse(QEvent::MouseMove, x.p->centre(row) + QPointF(1, 0)); x.p->settle();
        QVERIFY(x.p->click(QStringLiteral("Hide"))); x.p->settle();
        QVERIFY(x.e->elements()[4].isHidden());
        // Dragged below the two under it.
        const auto before = names();
        QCOMPARE(before, (QStringList{"Main", "Translation", "Shape", "Star", "Picture", "Lost"}));
        x.p->drag(x.p->centre(row), {0, 76});
        QCOMPARE(names(), (QStringList{"Main", "Translation", "Picture", "Shape", "Star", "Lost"}));
        QCOMPARE(x.d.changes(), 3);
        x.p->click(x.p->centre(x.p->find(QStringLiteral("Star"))), Qt::RightButton); x.p->fade();
        x.p->picture(QStringLiteral("p-object"));
        QVERIFY(x.p->click(QStringLiteral("Send to back"))); x.p->fade();
        QCOMPARE(names().mid(0, 3), (QStringList{"Picture", "Shape", "Star"})); // all three are chosen, and keep their order
        NO_COMPLAINTS(*x.p);
    }
    void aTypedNameStaysWithItsObject()
    {
        Edit x(2, everything);
        const auto name = [&](int i) { return x.e->elements()[i].name(); };
        const auto typeName = [&](const char *words) { auto *f = x.p->find(QStringLiteral("Object name")); QVERIFY(f); x.p->click(x.p->centre(f)); x.p->type(QLatin1String(words)); };
        auto *c = x.p->part<CanvasItem>();
        // Another object on the canvas, in the list, another page of the inspector, another slide: the name is where it was typed.
        x.select({2}); typeName("Frame");
        x.p->click(c->mapToScene(c->toView({1500, 200})));
        QCOMPARE(x.e->selection(), QSet<QString>{x.id(3)});
        QCOMPARE(name(2), QStringLiteral("Frame")); QCOMPARE(name(3), QStringLiteral("Star"));
        typeName("Gold star");
        QVERIFY(x.p->click(QStringLiteral("Frame")));
        QCOMPARE(x.e->selection(), QSet<QString>{x.id(2)});
        QCOMPARE(name(3), QStringLiteral("Gold star")); QCOMPARE(name(2), QStringLiteral("Frame"));
        typeName("Card");
        QVERIFY(x.p->click(QStringLiteral("Builds")));
        QCOMPARE(name(2), QStringLiteral("Card"));
        x.p->click(x.p->centre(first(*x.p, QStringLiteral("Shape"))));
        typeName("Panel");
        QVERIFY(x.p->click(QStringLiteral("Slide 2")));
        QTest::qWait(60);
        QCOMPARE(x.d.slide().elements()[2].name(), QStringLiteral("Panel"));
        QCOMPARE(x.d.changes(), 4);
        NO_COMPLAINTS(*x.p);
    }
    void theInspectorKeepsThePageChosen()
    {
        Edit x(1, everything);
        x.select({0}); QCOMPARE(x.sheet->tab(), QStringLiteral("text"));
        // Shape is wanted now, also for the next text and after nothing was selected.
        x.p->click(x.p->centre(first(*x.p, QStringLiteral("Shape")))); // the page, not the object in the list
        QCOMPARE(x.sheet->tab(), QStringLiteral("shape"));
        x.select({1}); QCOMPARE(x.sheet->tab(), QStringLiteral("shape"));
        x.select({}); QCOMPARE(x.sheet->tab(), QStringLiteral("slide"));
        x.select({0}); QCOMPARE(x.sheet->tab(), QStringLiteral("shape"));
        QVERIFY(x.p->click(QStringLiteral("Text")));
        x.select({}); x.select({1}); QCOMPARE(x.sheet->tab(), QStringLiteral("text"));
        // An object without words has no page Text, but that is not a choice.
        x.select({2}); QCOMPARE(x.sheet->tab(), QStringLiteral("shape"));
        x.select({}); x.select({0}); QCOMPARE(x.sheet->tab(), QStringLiteral("text"));
    }
    void lockedObjectsCannotBeTouchedInTheInspector()
    {
        Edit x(1, everything);
        x.select({2});
        QVERIFY(x.p->find(QStringLiteral("Width"))->isEnabled());
        QVERIFY(x.p->click(QStringLiteral("Lock"))); x.p->settle();
        QVERIFY(x.e->elements()[2].isLocked());
        for (const char *f : {"Width", "Angle", "Opacity", "Align left", "Bring to front", "Fill", "Outline", "Shadow"}) QVERIFY2(!x.p->find(QLatin1String(f))->isEnabled(), f);
        QVERIFY(x.p->says(QStringLiteral("Locked. Unlock it to make changes.")));
        x.p->picture(QStringLiteral("i-locked"));
        // Its name and the lock itself are free.
        QVERIFY(x.p->write(QStringLiteral("Object name"), QStringLiteral("Fixed")));
        QCOMPARE(x.e->elements()[2].name(), QStringLiteral("Fixed"));
        // Several at once: one of them loose means they can be changed.
        x.select({2, 3});
        QVERIFY(x.p->says(QStringLiteral("2 objects")));
        QVERIFY(x.p->find(QStringLiteral("Width"))->isEnabled());
        QVERIFY(x.p->click(QStringLiteral("Lock"))); x.p->settle();
        QVERIFY(x.e->elements()[2].isLocked() && x.e->elements()[3].isLocked());
        QVERIFY(x.p->says(QStringLiteral("Locked. Unlock them to make changes.")));
        x.p->click(x.p->centre(first(*x.p, QStringLiteral("Unlock")))); x.p->settle();
        QVERIFY(!x.e->elements()[2].isLocked() && !x.e->elements()[3].isLocked());
        QTest::qWait(60);
        QCOMPARE(x.d.doc->undoName(), QStringLiteral("Unlock"));
        QVERIFY(x.p->find(QStringLiteral("Width"))->isEnabled());
        NO_COMPLAINTS(*x.p);
    }
    void namesThatAreCutAreToldInFull()
    {
        const QString name = QStringLiteral("A name for the second line of the translation that nobody could ever fit in here");
        Edit x(1, [&](ProSlide &s, Desk &) { auto l = s.elements(); l[0].setName(name); s.setElements(l); });
        const auto over = [&](const QString &row) { x.p->mouse(QEvent::MouseMove, x.p->centre(x.p->find(row)) - QPointF(60, 0)); QTest::qWait(700); x.p->settle(); };
        const auto tips = [&] { int n = 0; for (auto *i : x.p->visible()) if (i->property("text").toString() == name && !i->property("truncated").toBool()) ++n; return n; };
        QCOMPARE(tips(), 0);
        over(name); QCOMPARE(tips(), 1);
        x.p->picture(QStringLiteral("p-name"));
        over(QStringLiteral("Translation")); QTRY_COMPARE(tips(), 0);
    }
    void numbersAreTypedSteppedAndDragged()
    {
        Edit x(1, everything);
        x.select({2});
        const auto frame = [&] { return x.d.slide().elements()[2].frame(); };
        QVERIFY(x.p->write(QStringLiteral("Width"), QStringLiteral("412,5")));
        QCOMPARE(frame().width, 412.5);
        QCOMPARE(x.d.changes(), 1);
        auto *field = x.p->find(QStringLiteral("X"));
        QVERIFY(field);
        field->forceActiveFocus();
        x.p->key(Qt::Key_Up); x.p->key(Qt::Key_Up, Qt::ShiftModifier); x.p->key(Qt::Key_Down);
        QCOMPARE(frame().x, 210.0);
        QCOMPARE(x.d.changes(), 4);
        // By its caption: one step for the whole way.
        const QPointF caption = field->mapToScene(QPointF(12, 15));
        x.p->drag(caption, {60, 0});
        QCOMPARE(frame().x, 240.0);
        QCOMPARE(x.d.changes(), 5);
        // Nonsense puts back what was there.
        QVERIFY(x.p->write(QStringLiteral("Width"), QStringLiteral("wide")));
        QCOMPARE(frame().width, 412.5);
        QCOMPARE(x.p->find(QStringLiteral("Width"))->property("text").toString(), QStringLiteral("412.5"));
        QCOMPARE(x.d.changes(), 5);
        // Below the limits.
        QVERIFY(x.p->write(QStringLiteral("Height"), QStringLiteral("-20")));
        QCOMPARE(frame().height, 1.0);
        // Leaving the field for another object keeps the number with the one it was typed for.
        auto *w = x.p->find(QStringLiteral("Width"));
        w->forceActiveFocus(); QMetaObject::invokeMethod(w, "selectAll");
        x.p->type(QStringLiteral("99"));
        auto *c = x.p->part<CanvasItem>();
        x.p->click(c->mapToScene(c->toView({1500, 200})));
        QCOMPARE(x.e->selection(), QSet<QString>{x.id(3)});
        QCOMPARE(frame().width, 99.0);
        NO_COMPLAINTS(*x.p);
    }
    void slidersMakeOneStep()
    {
        Edit x(1, everything);
        x.select({2});
        auto *slider = [&] { QQuickItem *r = nullptr; for (auto *i : x.p->visible()) if (Page::nameOf(i) == QStringLiteral("Opacity") && i->property("text").isNull()) r = i; return r; }();
        QVERIFY(slider);
        const QPointF end = slider->mapToScene(QPointF(slider->width() - 7, slider->height() / 2));
        x.p->drag(end, {-40, 0});
        QTest::qWait(80);
        const double o = x.d.slide().elements()[2].opacity();
        QVERIFY2(o > 0.3 && o < 0.8, qPrintable(QString::number(o)));
        QCOMPARE(x.d.changes(), 1);
    }
    void coloursAreChosen()
    {
        Edit x(1, everything);
        x.select({2});
        QVERIFY(x.p->click(QStringLiteral("Fill colour"))); x.p->fade();
        x.p->picture(QStringLiteral("p-colour"));
        QVERIFY(x.p->write(QStringLiteral("Hex colour"), QStringLiteral("#ff8000")));
        const auto fill = [&] { return x.sheet->value("fillColor").value<QColor>().name(); };
        QCOMPARE(fill(), QStringLiteral("#ff8000"));
        QVERIFY(x.p->write(QStringLiteral("Hex colour"), QStringLiteral("0af")));
        QCOMPARE(fill(), QStringLiteral("#00aaff"));
        QVERIFY(x.p->click(QStringLiteral("#D94245")));
        QCOMPARE(fill(), QStringLiteral("#d94245"));
        QCOMPARE(x.d.changes(), 3);
        // Over the field: one step.
        auto *field = x.p->find(QStringLiteral("Saturation and brightness"));
        QVERIFY(field);
        x.p->drag(x.p->centre(field), {30, 20});
        QTest::qWait(80);
        QCOMPARE(x.d.changes(), 4);
        x.p->key(Qt::Key_Escape); x.p->fade();
        QCOMPARE(QSettings().value(QStringLiteral("recentColors")).toList().size(), 1);
        NO_COMPLAINTS(*x.p);
    }
    void fontsAreFoundByName()
    {
        Edit x(1);
        x.select({0});
        QVERIFY(x.p->click(QStringLiteral("Font"))); x.p->fade();
        x.p->picture(QStringLiteral("p-font"));
        x.p->type(QStringLiteral("courier new"));
        x.p->key(Qt::Key_Return, {}, QStringLiteral("\r"));
        QCOMPARE(x.sheet->value("family").toString(), QStringLiteral("Courier New"));
        QCOMPARE(x.d.changes(), 1);
        x.p->key(Qt::Key_Escape); x.p->fade();
        QCOMPARE(FontList::recent().first(), QStringLiteral("Courier New"));
        NO_COMPLAINTS(*x.p);
    }
    void notesAreKept()
    {
        Edit x(2);
        QVERIFY(x.p->click(QStringLiteral("Notes")));
        x.p->type(QStringLiteral("Slowly"));
        QVERIFY(x.p->click(QStringLiteral("Slide 2")));
        QCOMPARE(RichText::parse(x.d.slide(0).notesRTF().value_or(QByteArray())).text, QStringLiteral("Slowly"));
        QVERIFY(!x.d.slide(1).notesRTF());
        QCOMPARE(x.p->find(QStringLiteral("Notes"))->property("text").toString(), QString());
        QCOMPARE(x.d.changes(), 1);
    }
    void themesAreApplied()
    {
        Edit x(2);
        ThemeStore store(&x.d.ws);
        QVERIFY(!store.create(QStringLiteral("Evening/Plain")).isEmpty());
        QVERIFY(x.p->click(QStringLiteral("Apply a theme"))); x.p->fade();
        x.p->picture(QStringLiteral("theme-choice"));
        QVERIFY(x.p->click(QStringLiteral("Evening/Plain, Words"))); x.p->fade();
        QCOMPARE(x.d.slide(0).elements()[0].frame(), ProRect(120, 140, 1680, 800));
        QCOMPARE(x.d.slide(1).elements()[0].frame(), ProRect(160, 340, 1600, 300));
        QCOMPARE(x.d.changes(), 1);
        QVERIFY(x.p->click(QStringLiteral("Apply a theme"))); x.p->fade();
        QVERIFY(x.p->click(QStringLiteral("Whole presentation")));
        QVERIFY(x.p->click(QStringLiteral("Evening/Plain, Two languages"))); x.p->fade();
        QCOMPARE(x.d.slide(1).elements()[0].frame(), ProRect(120, 140, 1680, 500));
        QCOMPARE(x.d.changes(), 2);
        NO_COMPLAINTS(*x.p);
    }
    void showOpensOnTheSlideThatWasEdited()
    {
        Edit x;
        const QString third = x.d.doc->content().cues[2].id();
        x.e->show(third);
        x.p.reset();
        QCOMPARE(x.d.context.documents()->selectedCues(), QSet<QString>{third});
    }
    void aNarrowWindowKeepsRoomForTheCanvas()
    {
        Edit x(3, everything, {940, 560});
        QVERIFY(x.p->part<CanvasItem>()->width() >= 360);
        x.select({0});
        x.p->picture(QStringLiteral("edit-narrow"));
        NO_COMPLAINTS(*x.p);
    }
};
AMVON_TEST(PagesTests)
#include "PagesTests.moc"
