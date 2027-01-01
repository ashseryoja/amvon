#include "Desk.h"
#include <cmath>

class CanvasTests : public QObject {
    Q_OBJECT
    static void only(Desk &d, SlideEditor *e, const ProElement &x) { d.doc->edit("x", [&](ProPresentation &p) { auto s = *p.cues[0].slide(); s.setElements({x}); p.cues[0].setSlide(s); }); e->reload(); }
private slots:
    void movingIsOneUndoStep()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        const QString id = d.slide().elements()[0].id();
        const auto before = d.doc->content();
        pull(c, {900, 400}, {1000, 450});
        const auto f = element(d.slide(), id)->frame();
        QCOMPARE(f.x, 260); QCOMPARE(f.y, 390); QCOMPARE(f.width, 1600);
        QCOMPARE(e->selection(), QSet{id});
        QCOMPARE(d.doc->undoName(), "Move"); QCOMPARE(d.changes(), 1);
        d.doc->undo();
        QVERIFY(d.doc->content() == before);
        QCOMPARE(e->element(id)->frame().x, 160);
    }
    void snapsToTheMiddle()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        only(d, e, solidShape({100, 100, 300, 200}));
        // The middle of the slide is 960; stop a little short of it.
        pull(c, {250, 200}, {957, 300}, {});
        QCOMPARE(d.slide().elements()[0].frame().x + 150, 960);
        pull(c, {960, 300}, {950, 300});
        QCOMPARE(d.slide().elements()[0].frame().x + 150, 950);
    }
    void linesShowWhatItIsInLineWith()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        only(d, e, solidShape({100, 100, 300, 200}));
        const auto blue = [&](double x, double y) { // a place of the slide
            const auto i = c->snapshot(1);
            const QPoint v = c->toView({x, y}).toPoint();
            for (int dx = -1; dx <= 1; ++dx) for (int dy = -1; dy <= 1; ++dy) if (i.rect().contains(v + QPoint(dx, dy))) { const QColor q = i.pixelColor(v + QPoint(dx, dy)); if (q.blueF() > 0.9 && q.redF() < 0.5) return true; }
            return false;
        };
        const auto at = [&](double x, double y) { return c->toView({x, y}); };
        c->down(at(250, 200));
        QVERIFY(!blue(960, 20));
        c->moved(at(600, 200));
        QVERIFY(!blue(960, 21)); // the middle is only hinted at
        c->moved(at(957, 200));
        QVERIFY(blue(960, 20) && blue(960, 1000));
        QVERIFY(!blue(300, 540));
        c->moved(at(957, 538));
        QVERIFY(blue(960, 20) && blue(300, 540));
        if (const auto to = qEnvironmentVariable("AMVON_PICTURES"); !to.isEmpty()) c->snapshot(2).save(to + QStringLiteral("/alignment-lines.png"));
        c->up(at(957, 538));
        QVERIFY(!blue(960, 20) && !blue(300, 540));
        // A step with the arrows shows them for a moment too.
        c->press(Qt::Key_Left); QVERIFY(!blue(960, 20) && blue(300, 540));
        c->press(Qt::Key_Right); QVERIFY(blue(960, 20));
    }
    void resizesWithTheOppositeCornerFixed()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        only(d, e, solidShape({400, 300, 400, 200}));
        e->select({e->elements()[0].id()});
        pull(c, {800, 500}, {1000, 560});
        auto f = e->elements()[0].frame();
        QCOMPARE(f.x, 400); QCOMPARE(f.y, 300); NEAR(f.width, 600, 1.5); NEAR(f.height, 260, 1.5);
        // Shift keeps the proportions, a turned object keeps its far corner in place.
        e->applySelected("t", [](ProElement &x) { x.setRotation(90); x.setFrame({400, 300, 400, 200}); }); e->commit();
        const auto at = [&](int x, int y) { const auto o = e->elements()[0]; return placed(o).map(Handle{x, y}.in(rectOf(o))); };
        const QPointF fixed = at(-1, -1), pulled = at(1, 1);
        pull(c, pulled, pulled + QPointF(-100, 200), Qt::ControlModifier | Qt::ShiftModifier);
        f = e->elements()[0].frame();
        NEAR(f.width / f.height, 2, 0.01); QVERIFY(f.width > 500);
        NEAR(distance(at(-1, -1), fixed), 0, 0.01);
    }
    void severalObjectsResizeTogether()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        d.doc->edit("x", [&](ProPresentation &p) { auto s = *p.cues[0].slide(); s.setElements({solidShape({200, 200, 200, 200}), solidShape({600, 400, 200, 200})}); p.cues[0].setSlide(s); });
        e->selectAll();
        QCOMPARE(c->grips.handles().size(), 4); QVERIFY(!c->grips.knob());
        pull(c, {800, 600}, {1400, 1000});
        const auto l = d.slide().elements();
        NEAR(l[0].frame().width, 400, 2); NEAR(l[1].frame().x, 1000, 3); NEAR(l[1].frame().y, 600, 3); QCOMPARE(d.changes(), 2);
    }
    void rotatesByTheKnob()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        e->select({e->elements()[0].id()});
        const QPointF m = rectOf(e->elements()[0]).center();
        pull(c, c->toSlide(*c->grips.knob()), m + QPointF(300, 0), {});
        QCOMPARE(d.slide().elements()[0].rotation(), 90);
        pull(c, c->toSlide(*c->grips.knob()), m + QPointF(0, -300), {});
        QCOMPARE(d.slide().elements()[0].rotation(), 0);
        QVERIFY(!d.slide().elements()[0].raw.message(1)->has(4));
    }
    void frameShiftAndBehind()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        QStringList ids; for (const auto &x : e->elements()) ids.append(x.id());
        pull(c, {100, 300}, {1900, 1000}, {});
        QCOMPARE(e->selection(), QSet<QString>(ids.cbegin(), ids.cend()));
        click(c, {900, 750}, 1, Qt::ShiftModifier); QCOMPARE(e->selection(), QSet{ids[0]});
        // Where nothing lies behind, Ctrl adds and takes away as well.
        click(c, {900, 750}, 1, Qt::ControlModifier); QCOMPARE(e->selectedCount(), 2);
        click(c, {900, 750}, 1, Qt::ControlModifier); QCOMPARE(e->selection(), QSet{ids[0]});
        click(c, {20, 20}); QVERIFY(e->selection().isEmpty());
        e->insert({solidShape({160, 340, 1600, 300})}, "add"); e->select({});
        click(c, {900, 400}); QCOMPARE(e->selection(), QSet{e->elements()[2].id()});
        click(c, {900, 400}, 1, Qt::ControlModifier); QCOMPARE(e->selection(), QSet{ids[0]});
        QCOMPARE(d.changes(), 1);
    }
    void aClickTakesWhatLiesOnTop()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        const auto main = e->elements()[0].id();
        e->insert({solidShape({400, 200, 600, 400})}, "add"); e->commit();
        const auto front = e->elements()[2].id();
        const int before = d.changes();
        // The box behind is chosen; pressing where both lie moves it, a plain click takes the one that is seen.
        e->select({main});
        pull(c, {700, 450}, {760, 450});
        QCOMPARE(e->selection(), QSet{main});
        QCOMPARE(e->element(main)->frame().x, 220.0);
        QCOMPARE(e->element(front)->frame().x, 400.0);
        QCOMPARE(d.changes(), before + 1);
        click(c, {700, 450}); QCOMPARE(e->selection(), QSet{front});
        // With Shift nothing is taken instead: the click takes the chosen one away.
        e->select({main}); click(c, {700, 450}, 1, Qt::ShiftModifier); QVERIFY(e->selection().isEmpty());
        // A second click means what is seen as well, and with Ctrl what the first one reached.
        e->select({main}); click(c, {700, 450}, 2); QVERIFY(e->isTyping()); QCOMPARE(e->typing()->id, front);
        e->endTyping();
        e->select({front}); click(c, {700, 450}, 1, Qt::ControlModifier); QCOMPARE(e->selection(), QSet{main});
        click(c, {700, 450}, 2, Qt::ControlModifier); QVERIFY(e->isTyping()); QCOMPARE(e->typing()->id, main);
    }
    void aDoubleClickPutsTheCaretThere()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        const auto id = e->elements()[0].id();
        // Where the letters are is known once they are typed in.
        e->beginTyping(id);
        e->typing()->select(8, 8);
        const QPointF eighth = static_cast<QQuickItem *>(c)->inputMethodQuery(Qt::ImCursorRectangle).toRectF().center();
        e->endTyping(); e->select({});
        c->down(eighth, 1); c->up(eighth);
        c->down(eighth, 2);
        QVERIFY(e->isTyping());
        QCOMPARE(e->typing()->caret(), 8);
        QVERIFY(!e->typing()->hasSelection());
        // A third click takes the line.
        c->down(eighth, 3);
        QCOMPARE(c->selectedText().trimmed(), QStringLiteral("Morning light"));
        // Beside the words, still in the box: the nearest letter.
        e->endTyping();
        const auto edge = c->toView({1740, 610});
        c->down(edge, 1); c->up(edge); c->down(edge, 2);
        QVERIFY(e->isTyping());
        QCOMPARE(e->typing()->caret(), e->typing()->length());
        QCOMPARE(d.changes(), 0);
    }
    void commandsThatWouldDoNothingAreGrey()
    {
        Desk d;
        auto *e = d.editor();
        const auto on = [&](const char *title) { const auto *x = commands::find(QLatin1String(title)); return x && x->enabled(e); };
        SlideEditor::copiedStyle.reset();
        for (const char *t : {"Duplicate", "Delete", "Bring to front", "Lock or unlock", "Fill slide", "Align left", "Copy style", "Paste style", "Bold", "Bigger text"}) QVERIFY2(!on(t), t);
        QVERIFY(on("Add text") && on("Zoom in"));
        e->insert({solidShape({0, 0, 100, 100}), solidShape({200, 0, 100, 100}), solidShape({500, 0, 100, 100})}, "add"); e->commit();
        QVERIFY(on("Delete") && on("Align left") && on("Distribute horizontally"));
        e->copyStyle(); QVERIFY(on("Paste style"));
        QVERIFY(commands::run(QStringLiteral("Lock or unlock"), e));
        for (const char *t : {"Delete", "Fill slide", "Align left", "Distribute horizontally", "Paste style", "Bold", "Bigger text"}) QVERIFY2(!on(t), t);
        QVERIFY(on("Duplicate") && on("Bring to front") && on("Lock or unlock") && on("Hide or show") && on("Copy style"));
        // One loose object among them is enough.
        e->select(e->selection() + QSet{e->elements()[0].id()});
        QVERIFY(on("Delete") && on("Align left") && on("Bold"));
        QVERIFY(!on("Distribute horizontally"));
        SlideEditor::copiedStyle.reset();
    }
    void picturesOfOtherProgramsAreDrawnAgain()
    {
        Desk d;
        const auto path = d.dir.filePath(QStringLiteral("painted.png"));
        const auto paint = [&](const QColor &c, int side) { QImage i(side, side, QImage::Format_RGB32); i.fill(c); QVERIFY(i.save(path)); };
        auto *e = d.editor(); auto *c = d.canvas(e);
        auto x = solidShape({800, 40, 200, 200});
        fillWith(x, ProMedia(QUrl::fromLocalFile(path), ProMedia::Content::Image, {200, 200}));
        e->insert({x}, "add", false); e->commit();
        const auto seen = [&] { return QColor(c->snapshot(1).pixel(c->toView({900, 100}).toPoint())); };
        QCOMPARE(seen(), QColor(33, 33, 33)); // the sign for a missing file
        // It is there when the operator comes back from the other program, and another time it is another picture.
        paint(QColor(220, 30, 30), 40);
        emit qGuiApp->applicationStateChanged(Qt::ApplicationActive);
        QCOMPARE(seen(), QColor(220, 30, 30));
        QTest::qWait(100); // the look at the files on another thread is over
        paint(QColor(20, 40, 210), 60);
        emit qGuiApp->applicationStateChanged(Qt::ApplicationActive);
        QTRY_COMPARE(seen(), QColor(20, 40, 210));
    }
    void lockedAndHiddenObjectsStay()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        e->select({e->elements()[0].id()});
        QVERIFY(commands::run(QStringLiteral("Lock or unlock"), e));
        QCOMPARE(d.doc->undoName(), "Lock");
        const auto f = d.slide().elements()[0].frame();
        pull(c, {900, 400}, {1100, 500});
        QVERIFY(d.slide().elements()[0].frame() == f);
        e->select({d.slide().elements()[0].id()});
        QVERIFY(c->grips.handles().isEmpty());
        e->remove(); QCOMPARE(d.slide().elements().size(), 2);
        QVERIFY(commands::run(QStringLiteral("Lock or unlock"), e)); QVERIFY(!d.slide().elements()[0].isLocked());
        QVERIFY(commands::run(QStringLiteral("Hide or show"), e)); QVERIFY(d.slide().elements()[0].isHidden());
        QVERIFY(!c->grips.hit(c->toView({900, 400})));
    }
    void keysNudgeDeleteAndWalk()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        key(c, Qt::Key_Tab); QCOMPARE(e->selection(), QSet{e->elements()[0].id()});
        key(c, Qt::Key_Right); key(c, Qt::Key_Down, Qt::ShiftModifier);
        const auto f = d.slide().elements()[0].frame(); QCOMPARE(f.x, 161); QCOMPARE(f.y, 350);
        key(c, Qt::Key_Delete); QCOMPARE(d.slide().elements().size(), 1);
        key(c, Qt::Key_Z, Qt::ControlModifier); QCOMPARE(d.slide().elements().size(), 2);
        key(c, Qt::Key_Escape); key(c, Qt::Key_PageDown); QCOMPARE(e->slideID(), d.doc->content().cues[1].id());
        key(c, Qt::Key_Up); QCOMPARE(e->slideID(), d.doc->content().cues[0].id());
    }
    void escapeTakesTheGestureBack()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        c->down(c->toView({900, 400})); c->moved(c->toView({1000, 600}), Qt::ControlModifier);
        QVERIFY(e->elements()[0].frame().x != 160);
        key(c, Qt::Key_Escape); c->up(c->toView({1000, 600}));
        QCOMPARE(e->elements()[0].frame().x, 160); QCOMPARE(d.changes(), 0);
    }
    void altDragLeavesACopy()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        pull(c, {900, 400}, {900, 600}, Qt::ControlModifier | Qt::AltModifier);
        const auto l = d.slide().elements();
        QCOMPARE(l.size(), 3); QCOMPARE(l[0].frame().y, 340); QCOMPARE(l[2].frame().y, 540);
        QCOMPARE((QSet{l[0].id(), l[1].id(), l[2].id()}).size(), 3); QCOMPARE(l[2].raw.string(66), "future element");
    }
    void guidesComeFromTheRulers()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        c->down({5, 300}); c->moved(c->toView({480, 500}), Qt::ControlModifier); c->up(c->toView({480, 500}));
        QCOMPARE(guides(d.slide()).size(), 1); QVERIFY(guides(d.slide())[0].isVertical); QCOMPARE(guides(d.slide())[0].position, 480); QCOMPARE(d.changes(), 1);
        const auto at = c->toView({480, 900});
        c->down({at.x(), 5}); c->moved({5, 5}, Qt::ControlModifier); c->up({5, 200});
        QVERIFY(guides(d.slide()).isEmpty());
    }
    void drawsPathsAndLines()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        e->setToolName("pen");
        for (const QPointF &p : {QPointF(200, 200), QPointF(600, 200), QPointF(400, 500)}) click(c, p);
        c->down(c->toView({200, 200}));
        auto s = d.slide().elements().last();
        QVERIFY(isPathClosed(s)); QCOMPARE(s.path().size(), 3); QVERIFY(s.frame() == ProRect(200, 200, 400, 300)); QCOMPARE(e->toolName(), "select");
        e->setToolName("freehand");
        c->down(c->toView({100, 800}));
        for (int i = 1; i <= 40; ++i) c->moved(c->toView({100 + i * 20.0, 800 + std::sin(i / 5.0) * 100}));
        c->up({});
        s = d.slide().elements().last();
        QVERIFY(!isPathClosed(s)); QVERIFY(s.path().size() > 3 && s.path().size() < 30); NEAR(s.frame().width, 800, 5);
        e->insertLine(); e->commit();
        const auto end = onSlide(e->elements().last(), 1, 0.5);
        pull(c, end, {1500, 900});
        s = d.slide().elements().last();
        QVERIFY(isLine(s)); NEAR(distance(onSlide(s, s.path()[1].x, s.path()[1].y), {1500, 900}), 0, 1.5);
    }
    void editsPoints()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        e->insert({solidShape({400, 200, 400, 300})}, "a"); e->commit();
        const QString id = e->elements().last().id();
        e->setTool(SlideEditor::Tool::Points, id);
        pull(c, {800, 200}, {1000, 100});
        auto s = *element(d.slide(), id);
        QCOMPARE(shape(s).kind, ProShape::Kind::Custom); QVERIFY(s.frame() == ProRect(400, 100, 600, 400)); NEAR(distance(onSlide(s, s.path()[0].x, s.path()[0].y), {400, 200}), 0, 0.5);
        c->down(c->toView({400, 350}), 2); QCOMPARE(element(d.slide(), id)->path().size(), 5);
        key(c, Qt::Key_Delete); QCOMPARE(element(d.slide(), id)->path().size(), 4);
        c->down(c->toView({400, 500}), 2);
        int curved = 0; for (const auto &p : element(d.slide(), id)->path()) curved += p.isCurved();
        QCOMPARE(curved, 1);
    }
    void zoomKeepsThePointUnderThePointer()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        const QPointF v(700, 300), before = c->toSlide(v);
        c->zoom(2, v); NEAR(distance(c->toSlide(v), before) * 2, 0, 0.75); // the slide lies on whole pixels
        QCOMPARE(e->zoom(), 2);
        QVERIFY(commands::run(KeyShortcut("Ctrl+0"), e)); QVERIFY(c->fits()); QVERIFY(c->boundingRect().contains(c->slideRect()));
        QVERIFY(commands::run(KeyShortcut("Ctrl+="), e)); QVERIFY(!c->fits());
    }
    void theMiddleButtonMovesTheSlideAndNothingOnIt()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        const auto send = [&](QEvent::Type type, const QPointF &v, Qt::MouseButton b, Qt::MouseButtons held) { QMouseEvent m(type, v, v, b, held, {}); QCoreApplication::sendEvent(c, &m); };
        const QPointF was = c->origin(), at = c->toView({900, 400});
        send(QEvent::MouseButtonPress, at, Qt::MiddleButton, Qt::MiddleButton);
        send(QEvent::MouseMove, at + QPointF(40, -25), Qt::NoButton, Qt::MiddleButton);
        NEAR(distance(c->origin(), was + QPointF(40, -25)), 0, 1);
        QVERIFY(!c->fits());
        send(QEvent::MouseButtonRelease, at + QPointF(40, -25), Qt::MiddleButton, {});
        send(QEvent::MouseMove, at, Qt::NoButton, {});
        NEAR(distance(c->origin(), was + QPointF(40, -25)), 0, 1);
        QCOMPARE(d.changes(), 0); QVERIFY(e->selection().isEmpty());
        // While an object is being dragged it does nothing, and the object arrives.
        const auto move = [&](const QPointF &v) { c->moved(c->toView(v), Qt::ControlModifier); };
        c->down(c->toView({900, 400})); move({950, 400});
        send(QEvent::MouseButtonPress, c->toView({950, 400}), Qt::MiddleButton, Qt::LeftButton | Qt::MiddleButton);
        move({1000, 450}); c->up(c->toView({1000, 450}));
        QCOMPARE(d.slide().elements()[0].frame().x, 260); QCOMPARE(d.changes(), 1);
    }
    void handlesSayWhichWayTheyPull()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        only(d, e, solidShape({700, 400, 500, 300}));
        e->selectAll();
        const auto over = [&](double x, double y) { const auto h = c->grips.handleAt(c->toView({x, y})); return h ? c->grips.cursor(*h) : Qt::ArrowCursor; };
        QCOMPARE(over(700, 550), Qt::SizeHorCursor); QCOMPARE(over(950, 400), Qt::SizeVerCursor);
        QCOMPARE(over(700, 400), Qt::SizeFDiagCursor); QCOMPARE(over(1200, 400), Qt::SizeBDiagCursor);
        QCOMPARE(over(950, 550), Qt::ArrowCursor);
        // Turned by a quarter, the left side lies on top.
        e->applySelected(QStringLiteral("Rotate"), [](ProElement &x) { x.setRotation(90); });
        QCOMPARE(over(950, 300), Qt::SizeVerCursor);
    }
    void alignsDistributesAndOrders()
    {
        Desk d;
        auto *e = d.editor();
        d.doc->edit("x", [&](ProPresentation &p) { auto s = *p.cues[0].slide(); s.setElements({solidShape({0, 0, 100, 100}), solidShape({150, 300, 100, 100}), solidShape({900, 50, 100, 100})}); p.cues[0].setSlide(s); });
        QStringList ids; for (const auto &x : e->elements()) ids.append(x.id());
        e->selectAll(); e->distribute(true); e->commit(); QCOMPARE(e->elements()[1].frame().x, 450);
        e->align(SlideEditor::Side::Bottom); e->commit(); for (const auto &x : e->elements()) QCOMPARE(x.frame().y, 300);
        e->select({ids[0]}); e->align(SlideEditor::Side::CenterX); e->commit(); QCOMPARE(e->elements()[0].frame().x, 910);
        const auto order = [&] { QStringList l; for (const auto &x : d.slide().elements()) l.append(x.id()); return l; };
        e->arrange(SlideEditor::Order::Forward); QCOMPARE(order(), (QStringList{ids[1], ids[0], ids[2]}));
        e->arrange(SlideEditor::Order::Front); QCOMPARE(order(), (QStringList{ids[1], ids[2], ids[0]}));
        e->arrange(SlideEditor::Order::Back); QCOMPARE(order(), ids);
        e->move(ids[0], ids[1]); QCOMPARE(order(), (QStringList{ids[1], ids[0], ids[2]}));
        e->fillSlide(); QVERIFY(element(d.slide(), ids[0])->frame() == ProRect(0, 0, 1920, 1080));
    }
    void copiesObjectsBetweenSlides()
    {
        Desk d;
        auto *e = d.editor();
        e->select({e->elements()[0].id()});
        QVERIFY(e->copy()); QCOMPARE(d.board->text(), "Morning light\nover the hills");
        e->paste(); e->commit();
        QCOMPARE(d.slide().elements().size(), 3); QCOMPARE(d.slide().elements()[2].frame().x, 180); QCOMPARE(d.slide().elements()[2].raw.string(66), "future element");
        e->step(1); e->paste(); e->commit();
        QCOMPARE(d.slide(1).elements()[2].frame().x, 160); QVERIFY(d.slide(1).elements()[2].id() != d.slide(0).elements()[2].id());
        d.board.reset(new QMimeData); d.board->setText("From elsewhere\r\nsecond\r\n");
        e->paste(); e->commit(); QCOMPARE(RichText::plain(d.slide(1).elements().last()), "From elsewhere\nsecond");
        QImage i(300, 200, QImage::Format_RGB32); i.fill(Qt::red);
        d.board.reset(new QMimeData); d.board->setImageData(i);
        e->paste(); e->commit();
        const auto m = d.slide(1).elements().last().fillMedia();
        QVERIFY(m); QVERIFY(QFile::exists(m->url()->toLocalFile())); QCOMPARE(d.slide(1).elements().last().frame().width, 300);
    }
    void droppedPicturesComeToThePointer()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        const QString file = d.dir.filePath("picture.png");
        QImage i(4000, 2000, QImage::Format_RGB32); i.fill(Qt::blue); QVERIFY(i.save(file));
        QMimeData m; m.setUrls({QUrl::fromLocalFile(file)});
        QVERIFY(c->drop(&m, c->toView({600, 500})));
        const auto x = d.slide().elements().last();
        QCOMPARE(x.name(), "picture"); QVERIFY(isAspectLocked(x)); NEAR(x.frame().width / x.frame().height, 2, 0.01); NEAR(x.frame().x + x.frame().width / 2, 600, 1); QCOMPARE(d.changes(), 1);
        auto *notices = d.context.ui()->notices(); QVERIFY(!notices->now());
        QVERIFY(files::write(d.dir.filePath("words.txt"), "x"));
        m.setUrls({QUrl::fromLocalFile(d.dir.filePath("words.txt"))}); c->drop(&m, {500, 300});
        QCOMPARE(d.changes(), 1); QVERIFY(notices->now());
    }
    void slidesAreAddedCopiedAndDeleted()
    {
        Desk d;
        auto *e = d.editor();
        e->addSlide(); QCOMPARE(d.doc->content().cues.size(), 3);
        QCOMPARE(e->slides()[1].id, e->slideID()); QCOMPARE(RichText::plain(e->elements()[0]), ""); QCOMPARE(e->elements().size(), 2); QCOMPARE(RichText::baseStyle(e->elements()[0]).character.size, 96);
        e->show(d.doc->content().cues[0].id()); e->addSlide(true); QCOMPARE(RichText::plain(e->elements()[0]), "Morning light\nover the hills");
        e->deleteSlide(); e->deleteSlide(); QCOMPARE(d.doc->content().cues.size(), 2);
        d.doc->undo(); QCOMPARE(e->slides().size(), 3);
        e->copySlide(e->slides()[0].id); e->pasteSlides(); QCOMPARE(e->slides().size(), 4); QCOMPARE(d.doc->content().cues.last().raw.string(88), "future cue");
    }
    void drawsWhatTheOutputShows()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        e->insertShape({ProShape::Kind::Star}, "Star"); e->commit();
        const auto i = c->snapshot(1);
        // The background of the slide, and the black around it.
        QCOMPARE(QColor(i.pixel(c->toView({60, 60}).toPoint())).name(), ProColor(0.05, 0.10, 0.16).color().name());
        QCOMPARE(QColor(i.pixel(30, 600)).lightness(), 0);
    }
    void undoStaysNearTheSlideTakenBack()
    {
        Desk d(3);
        auto *e = d.editor(1);
        e->addSlide();
        const QString made = e->slideID();
        QCOMPARE(d.doc->content().cues.size(), 4);
        QCOMPARE(e->slides()[2].id, made);
        // Empty boxes in the look of the slide it stands behind.
        QCOMPARE(e->elements().size(), 2);
        QCOMPARE(RichText::plain(e->elements()[0]), QString());
        QCOMPARE(RichText::baseStyle(e->elements()[0]).character.size, 96.0);
        e->undo();
        QVERIFY(e->slideID() == d.doc->content().cues[2].id());
        e->addSlide();
        e->undo(); // it was the last one
        QVERIFY(e->slideID() == d.doc->content().cues[2].id());
        e->redo();
        QCOMPARE(d.doc->content().cues.size(), 4);
        QVERIFY(e->slideID() == d.doc->content().cues[2].id());
    }
    /// Everything that is drawn over the slide, to be looked at: AMVON_PICTURES=<folder>.
    void picturesOfHandlesLinesAndOutlines()
    {
        const QString to = qEnvironmentVariable("AMVON_PICTURES");
        if (to.isEmpty()) QSKIP("only for looking at");
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        const auto picture = [&](const char *name) { QVERIFY(c->snapshot(2).save(to + QStringLiteral("/canvas-%1.png").arg(QLatin1String(name)))); };
        const auto at = [&](double x, double y) { return c->toView({x, y}); };
        using T = SlideEditor::Tool;
        // Guides from both rulers.
        c->down({500, 10}); c->moved(at(900, 250), Qt::ControlModifier); picture("guide-pulled"); c->up(at(900, 250));
        c->down({10, 400}); c->moved(at(300, 300), Qt::ControlModifier); c->up(at(300, 300));
        click(c, {900, 400}); picture("chosen");
        click(c, {900, 750}, 1, Qt::ShiftModifier); picture("two-chosen");
        c->options->setShowsGrid(true); c->options->setShowsSafeArea(true); picture("grid");
        c->options->setShowsGrid(false); c->options->setShowsSafeArea(false);
        click(c, {900, 400}, 2); picture("typing"); e->endTyping();
        // Objects turned, small, locked, and words that do not fit.
        d.doc->edit("x", [&](ProPresentation &p) {
            auto s = *p.cues[0].slide();
            auto turned = solidShape({200, 200, 400, 200}), tiny = solidShape({900, 200, 30, 20}), held = solidShape({1200, 200, 300, 200});
            turned.setRotation(30); held.setLocked(true);
            s.setElements({turned, tiny, held, box(QStringLiteral("Long"), QStringLiteral("Words that are far too long\nfor the room they have\nhere"), {200, 700, 500, 120}, 90)});
            p.cues[0].setSlide(s);
        });
        e->reload();
        click(c, {400, 300}); picture("turned"); click(c, {915, 210}); picture("tiny");
        e->select({e->elements()[2].id()}); picture("locked");
        c->down(at(400, 300)); c->moved(at(500, 310)); c->moved(at(960, 540)); picture("moving"); c->up(at(960, 540));
        c->press(Qt::Key_Right); picture("nudged");
        c->down(at(100, 100)); c->moved(at(1000, 600)); picture("frame"); c->up(at(1000, 600));
        // Lines and outlines.
        e->setTool(T::Pen);
        c->down(at(300, 300)); c->up(at(300, 300)); c->down(at(700, 250)); c->moved(at(800, 400)); c->up(at(800, 400)); c->moved(at(1000, 900)); picture("pen");
        c->press(Qt::Key_Return);
        click(c, {500, 200}, 2); e->setTool(T::Points, e->elements().last().id());
        c->down(at(700, 250)); c->up(at(700, 250)); picture("points");
        e->setTool(T::Select); picture("line");
        e->setTool(T::Freehand);
        c->down(at(300, 900)); for (int i = 1; i < 40; ++i) c->moved(at(300 + 30 * i, 900 + 80 * std::sin(i / 4.0))); picture("freehand"); c->up(at(1470, 900)); picture("freehand-done");
        c->zoom(2, QPointF(500, 300)); picture("zoomed");
    }
};
AMVON_TEST(CanvasTests)
#include "CanvasTests.moc"
