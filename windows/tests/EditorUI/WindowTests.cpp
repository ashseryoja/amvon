#include "Page.h"
#include "EditorUI/Module.h"
#include "EditorUI/QuickEdit.h"
#include "EditorUI/QuickStyle.h"
#include "EditorUI/Themes.h"
#include <QInputMethodEvent>
#include <QSettings>

/// The small panel over the slides, driven by clicks and keys, and the windows of the module.
class WindowTests : public QObject {
    Q_OBJECT
    /// Slides in the middle of a window, panels beside them, and something that has the keys.
    struct Stage {
        Desk d;
        QQmlEngine engine;
        std::unique_ptr<FeatureModule> module;
        Page p;
        QQuickItem *slides;
        QRectF room{150, 48, 900, 660};
        explicit Stage(int n = 3) : d(n), module(makeEditorUI()), p(QStringLiteral("../Design/ListMenu"), {}, {1200, 800})
        {
            d.context.setProperty("engine", QVariant::fromValue<QObject *>(&p.engine));
            d.context.ui()->setMode(QStringLiteral("show"));
            module->activate(&d.context);
            slides = new QQuickItem(p.window.contentItem());
            slides->setParent(&p.window);
            slides->setSize({1200, 800});
            slides->setFlag(QQuickItem::ItemIsFocusScope);
            slides->forceActiveFocus();
        }
        void open(int slide = 1, const QRectF &place = {200, 200, 250, 140}) { d.context.quickEdit(d.doc->content().cues[slide].id(), d.doc, place, room, &p.window); p.fade(); }
        QuickSurface *view() const { QuickSurface *r = nullptr; Page::walk(p.window.contentItem(), [&](QQuickItem *i) { if (auto *q = qobject_cast<QuickSurface *>(i)) r = q; }); return r; }
        bool isOpen() { p.fade(); return view(); }
        TypingSession *typing() const { auto *v = view(); return v ? v->editor()->typing() : nullptr; }
        /// A press at a place of the slide.
        void press(double x, double y, Qt::MouseButton b = Qt::LeftButton) { auto *v = view(); p.click(v->mapToScene(v->toView({x, y})), b); }
        QString words(int slide, int box) const { return RichText::styled(d.slide(slide).elements()[box]).text; }
        QString box(int slide, int i) const { return d.slide(slide).elements()[i].id(); }
        void key(int k, Qt::KeyboardModifiers m = {}) { p.key(k, m); }
    };
    static QString second() { return QStringLiteral("Rivers run slowly\nto the open sea"); }
private slots:
    void init() { QSettings().clear(); }
    void everyBoxOfTheSlideIsTypedIn()
    {
        Stage s;
        const auto before = s.d.doc->content();
        s.open();
        QVERIFY(s.view());
        QVERIFY(s.view()->width() >= 480);
        const QRectF at(s.view()->mapToScene({}), s.view()->size());
        QVERIFY2(s.room.contains(at.adjusted(-8, 0, 8, 8)), "the panel covers what lies beside the slides");
        QCOMPARE(at.topLeft(), QPointF(200, 200)); // over the slide it is about
        QVERIFY(s.p.says("Slide 2 · Verse 1"));
        // The first box is ready for typing at once, the caret after the last letter.
        QVERIFY(s.typing());
        QCOMPARE(s.typing()->id, s.box(1, 0));
        QVERIFY(s.view()->hasActiveFocus());
        QCOMPARE(s.typing()->caret(), s.typing()->length());
        s.p.type("!");
        s.p.picture("quick-edit");
        // One click on the words of the other box is enough. What was typed in the first one is in the presentation by then.
        s.press(960, 760);
        QCOMPARE(s.typing()->id, s.box(1, 1));
        QCOMPARE(s.words(1, 0), second() + "!");
        s.key(Qt::Key_End, Qt::ControlModifier);
        s.p.type("?");
        NO_COMPLAINTS(s.p);
        QVERIFY(s.p.click("Close and keep the changes"));
        QVERIFY(!s.isOpen());
        QCOMPARE(s.words(1, 1), QString("second line 2?"));
        QVERIFY(s.slides->hasActiveFocus()); // the keys belong to the slides again
        // Nothing but these words changed, and nothing went to a screen.
        QVERIFY(!s.d.context.live()->slide() && !s.d.context.live()->announcement());
        auto now = s.d.doc->content();
        for (const auto &c : now.cues) {
            QCOMPARE(c.raw.string(88), std::optional<QString>("future cue"));
            QCOMPARE(c.slide()->raw.string(77), std::optional<QString>("future slide"));
            for (const auto &x : c.slide()->elements()) QCOMPARE(x.raw.string(66), std::optional<QString>("future element"));
        }
        now.cues[1] = before.cues[1];
        QVERIFY(now == before);
        // Each box is undone on its own.
        s.d.doc->undo();
        QCOMPARE(s.words(1, 1), QString("second line 2"));
        QCOMPARE(s.words(1, 0), second() + "!");
        s.d.doc->undo();
        QVERIFY(s.d.doc->content() == before);
    }
    void aClickPutsTheCaretWhereItIs()
    {
        Stage s;
        s.open(0);
        const auto lines = TextLayout(s.d.slide(0).elements()[0]).lines();
        s.press(lines[0].rect.left() + 2, lines[0].rect.center().y());
        QCOMPARE(s.typing()->caret(), 0);
        auto *same = s.typing();
        s.press(lines[1].rect.right() - 2, lines[1].rect.center().y());
        QCOMPARE(s.typing(), same);
        QCOMPARE(s.typing()->caret(), s.typing()->length());
        s.press(lines[1].rect.left() + 2, lines[1].rect.center().y());
        QCOMPARE(s.typing()->caret(), int(qstrlen("Morning light\n")));
        // Dragging chooses letters, two clicks a word.
        auto *v = s.view();
        const auto at = [&](double x, int line) { return v->mapToScene(v->toView({x, lines[line].rect.center().y()})); };
        s.p.drag(at(lines[0].rect.left() + 1, 0), {v->toView({lines[0].rect.width(), 0}).x() + 4, 0});
        QCOMPARE(s.typing()->selectionLength(), int(qstrlen("Morning light")));
        s.p.time += 3000;
        const auto word = at(lines[0].rect.left() + 20, 0);
        for (int i = 0; i < 2; ++i) { s.p.mouse(QEvent::MouseButtonPress, word); s.p.mouse(QEvent::MouseButtonRelease, word); }
        QCOMPARE(s.typing()->selectionLength(), int(qstrlen("Morning")));
        // Right click: the menu of text fields.
        s.p.click(word, Qt::RightButton); s.p.fade();
        QVERIFY(s.p.click("Select all")); s.p.fade();
        QCOMPARE(s.typing()->selectionLength(), s.typing()->length());
        // Beside every box typing ends and the panel stays, with the keys.
        s.press(30, 30);
        QVERIFY(!s.typing() && s.isOpen() && s.view()->hasActiveFocus());
        s.key(Qt::Key_Return);
        QCOMPARE(s.typing()->id, s.box(0, 0));
    }
    void keysGoAroundTheBoxesAndOut()
    {
        Stage s;
        s.open();
        s.key(Qt::Key_Tab); QCOMPARE(s.typing()->id, s.box(1, 1));
        s.key(Qt::Key_Tab); QCOMPARE(s.typing()->id, s.box(1, 0));
        s.key(Qt::Key_Backtab, Qt::ShiftModifier); QCOMPARE(s.typing()->id, s.box(1, 1));
        s.key(Qt::Key_Home, Qt::ControlModifier);
        s.p.type("New ");
        s.key(Qt::Key_Escape);
        QVERIFY(!s.isOpen());
        QCOMPARE(s.words(1, 1), QString("New second line 2"));
        QVERIFY(!s.words(1, 0).contains(u'\t'));
        QVERIFY(s.slides->hasActiveFocus());
        // Ctrl+W, which closes the window in front, closes the panel first.
        s.open();
        QVERIFY(!s.view()->take("Ctrl+B"));
        QVERIFY(s.view()->take("Ctrl+W"));
        QVERIFY(!s.isOpen());
    }
    void thePanelStaysOnItsSlideWhileTheShowGoesOn()
    {
        Stage s;
        s.open();
        auto *v = s.view();
        s.d.context.commands()->show(s.d.doc->content().cues[0].id(), s.d.doc);
        s.d.context.documents()->setSelectedCues({s.d.doc->content().cues[2].id()});
        s.p.settle();
        QCOMPARE(s.view(), v);
        QCOMPARE(v->editor()->slideID(), s.d.doc->content().cues[1].id());
        QVERIFY(s.typing());
        // A click beside it takes the keys and leaves the panel. Asked for the same slide it only takes the keys again.
        s.slides->forceActiveFocus();
        QVERIFY(!v->hasActiveFocus());
        s.open();
        QCOMPARE(s.view(), v);
        QVERIFY(v->hasActiveFocus());
        // For another slide it moves there with the words kept.
        s.key(Qt::Key_Home, Qt::ControlModifier);
        s.p.type("Oh ");
        s.open(2);
        QCOMPARE(s.view()->editor()->slideID(), s.d.doc->content().cues[2].id());
        QVERIFY(s.words(1, 0).startsWith("Oh Rivers"));
        QVERIFY(s.p.says("Slide 3 · Chorus"));
    }
    void anotherSongAnotherModeOrADeletedSlideCloseIt()
    {
        Stage s;
        const auto type = [&] { s.key(Qt::Key_Home, Qt::ControlModifier); s.p.type("x"); };
        s.open(); type();
        s.d.context.ui()->setMode("edit");
        QVERIFY(!s.isOpen());
        QVERIFY(s.words(1, 0).startsWith("xRivers"));
        s.d.context.ui()->setMode("show");
        s.open(); type();
        auto *other = s.d.context.documents()->create("Other", s.d.ws.libraries().first());
        s.d.context.documents()->setCurrent(other);
        QVERIFY(!s.isOpen());
        QVERIFY(s.words(1, 0).startsWith("xxRivers"));
        s.d.context.documents()->setCurrent(s.d.doc);
        s.open(2);
        const QString gone = s.d.doc->content().cues[2].id();
        s.d.doc->edit("Delete slide", [&](ProPresentation &p) { p.cues.removeIf([&](const ProCue &c) { return c.id() == gone; }); for (auto &g : p.groups) { auto l = g.cueIDs(); l.removeAll(gone); g.setCueIDs(l); } });
        QVERIFY(!s.isOpen());
        QCOMPARE(s.d.doc->content().cues.size(), 2);
    }
    void undoReachesWhatWasTypedBefore()
    {
        Stage s;
        s.open();
        s.key(Qt::Key_Home, Qt::ControlModifier);
        s.p.type("Now ");
        s.key(Qt::Key_Tab);
        QCOMPARE(s.words(1, 0), "Now " + second());
        s.key(Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(s.words(1, 0), second());
        QVERIFY(s.isOpen());
        QCOMPARE(RichText::styled(s.view()->editor()->slide().elements()[0]).text, second());
    }
    void wordsUnderThePointerWinOverTheBoxAbove()
    {
        Stage s;
        s.d.doc->edit("Overlap", [](ProPresentation &p) {
            auto a = *p.cues[0].slide();
            auto clock = box("Clock", "12:00", {0, 900, 400, 100});
            clock.setLocked(true);
            a.setElements({box("Low", "low words", {0, 0, 1920, 1080}, 80), clock, box("High", "high words", {0, 100, 1920, 300}, 80)});
            p.cues[0].setSlide(a);
        });
        s.open(0);
        const auto name = [&](double x, double y) { const auto h = s.view()->hit(s.view()->toView({x, y})); return h ? h->name() : QString(); };
        QCOMPARE(name(960, 250), QString("High"));
        QCOMPARE(name(960, 540), QString("Low"));
        QCOMPARE(name(100, 120), QString("High"));
        QCOMPARE(name(100, 950), QString("Low"));
    }
    void thePanelStaysInsideTheProgram()
    {
        const QRectF room(0, 0, 1400, 850);
        const ProSize wide{1920, 1080};
        const auto a = QuickEdit::layout({300, 125, 400, 225}, wide, room);
        QCOMPARE(a.slide, QSizeF(560, 315));
        // The slide in the panel begins where the slide under it begins.
        QCOMPARE(a.frame.topLeft() + QPointF(QuickEdit::edge, QuickEdit::head), QPointF(300, 125));
        for (const auto &p : {QRectF(1300, 700, 250, 140), QRectF(-50, -90, 250, 140)}) QVERIFY(room.contains(QuickEdit::layout(p, wide, room).frame));
        const auto tall = QuickEdit::layout({0, 0, 300, 500}, {1080, 1920}, room);
        QVERIFY(room.contains(tall.frame));
        QVERIFY(qAbs(tall.slide.height() / tall.slide.width() - 1920.0 / 1080) < 0.01);
        // By its bar it can be moved, but not out of the window.
        Stage s;
        s.open();
        const QPointF was = s.view()->mapToScene({});
        s.p.drag(was + QPointF(300, -20), {60, 40});
        const QPointF now = s.view()->mapToScene({});
        QVERIFY2(qAbs(now.x() - was.x() - 60) < 15 && qAbs(now.y() - was.y() - 40) < 15, qPrintable(QStringLiteral("%1, %2").arg(now.x() - was.x()).arg(now.y() - was.y())));
        s.p.drag(now + QPointF(300, -20), {-900, -900});
        QCOMPARE(s.view()->mapToScene({}), QPointF(QuickEdit::edge, QuickEdit::head));
        // A little room beside the panels: the whole window is used.
        s.key(Qt::Key_Escape); s.p.fade();
        s.room = {900, 48, 200, 660};
        s.open(1, {920, 60, 160, 90});
        QVERIFY(QRectF(0, 0, 1200, 800).contains(QRectF(s.view()->mapToScene({}), s.view()->size())));
        QCOMPARE(s.view()->width(), 480.0);
    }

    void theModuleRegistersEverything()
    {
        Stage s;
        const auto ids = [&](const char *slot) { QStringList l; for (const auto &x : s.d.context.ui()->entries(QString::fromLatin1(slot))) l.append(x.toMap()["id"].toString()); return l; };
        QCOMPARE(ids("mode"), QStringList{"edit"});
        QCOMPARE(ids("window"), QStringList{"themes"});
        QCOMPARE(ids("toolbar"), QStringList{"quickStyle"});
        QVERIFY(s.d.context.editSlide && s.d.context.quickEdit);
        QList<KeyShortcut> keys;
        for (const auto &c : commands::all()) if (c.key.isValid()) { for (const auto &k : keys) QVERIFY2(!k.matches(c.key), qPrintable(c.title)); keys.append(c.key); }
    }
    void aSlideFromElsewhereHasAWindowWithItsOwnUndo()
    {
        Stage s;
        QStringList titles;
        std::unique_ptr<Page> page;
        std::vector<std::unique_ptr<QQuickWindow>> made;
        QList<SlideEditor *> editors;
        s.d.context.ui()->newWindow = [&](const QString &title, const QUrl &, const QVariantMap &v) { titles.append(title); editors.append(v["editor"].value<SlideEditor *>()); made.push_back(std::make_unique<QQuickWindow>()); return made.back().get(); };
        std::optional<ProSlide> saved;
        s.d.context.editSlide("Prop", s.d.slide(), [&](const ProSlide &x) { saved = x; });
        QCOMPARE(titles, QStringList{"Prop"});
        QCOMPARE(made[0]->minimumSize(), QSize(760, 460));
        // Asked for the same one again, the window comes to the front instead of a second one.
        s.d.context.editSlide("Prop", s.d.slide(), [&](const ProSlide &x) { saved = x; });
        QCOMPARE(titles.size(), 1);
        s.d.context.editSlide("Mask", s.d.slide(1), [](const ProSlide &) {});
        QCOMPARE(titles.size(), 2);
        auto *e = editors[0];
        Page p("SlideWindow", {{"editor", QVariant::fromValue(e)}}, {1060, 632});
        QVERIFY(p.page);
        p.page->setSize({1060, 632}); p.settle();
        p.picture("slide-window");
        QVERIFY(!p.has("Slides"));
        QVERIFY(p.click("Add text")); p.settle();
        p.type("Hello");
        QCOMPARE(s.d.steps(), s.d.start);
        p.key(Qt::Key_Escape);
        QCOMPARE(saved->elements().size(), 3);
        QCOMPARE(RichText::styled(saved->elements()[2]).text, QString("Hello"));
        QCOMPARE(saved->raw.string(77), std::optional<QString>("future slide"));
        while (e->canUndo()) p.key(Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(saved->elements().size(), 2);
        QVERIFY(*saved == s.d.slide());
        QVERIFY(!s.d.doc->canUndo() || s.d.steps() == s.d.start);
        // A number changed in the inspector goes back from its field too.
        e->select({e->elements()[0].id()}); p.settle();
        QVERIFY(p.click("Shape")); p.settle();
        QVERIFY(p.write("Width", "700"));
        QCOMPARE(saved->elements()[0].frame().width, 700.0);
        p.settle(); // the canvas takes the keys back
        p.key(Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(saved->elements()[0].frame().width, 1600.0);
        QCOMPARE(p.find("Width")->property("text").toString(), QString("1600"));
        NO_COMPLAINTS(p);
    }
};
AMVON_TEST(WindowTests)
#include "WindowTests.moc"
