#include "Desk.h"
#include "Core/SlideActions.h"
#include "ShowUI/Drops.h"
#include "ShowUI/Menus.h"
#include <QElapsedTimer>
#include <QUrl>

using namespace amvon;
using namespace amvon::tests;

/// The pages as a person uses them: with the mouse and the keyboard.
class PageTests : public QObject {
    Q_OBJECT
    std::unique_ptr<Desk> d;
    ShowModel *m = nullptr;
    void open(const ProPresentation &p, const QByteArray &page = Desk::whole(), const QSize &size = {1440, 860})
    {
        d.reset();
        d = std::make_unique<Desk>(page, size);
        m = d->m;
        d->p.open(p);
        ready();
    }
    void ready() { d->settle(5); [&] { QTRY_VERIFY(!m->looks->isBusy() && !m->library->isBusy()); }(); d->settle(5); }
    QString onAir() const { return d->p.onAir(); }
    QString shown() const { QStringList l; for (const auto &e : m->slides->list()) l.append(wordsOf(e.info->cue)); return l.join(u','); }
    QString picked() const { QStringList l; for (const auto &e : m->slides->list()) if (m->selection->ids().contains(e.id)) l.append(wordsOf(e.info->cue)); return l.join(u','); }
    QQuickItem *grid() const { return qvariant_cast<QQuickItem *>(d->part("SlideBoard")->property("view")); }
    double place() const { return grid()->property("contentY").toDouble(); }
    static ProPresentation many(int n) { QStringList l; for (int i = 0; i < n; ++i) l.append(QStringLiteral("w%1").arg(i)); return song("Long", {{"Verse", l}}); }
    /// Opens a sidebar row by its name.
    bool row(const QString &name) const { for (auto *i : d->visible()) if (i->property("canDrag").isValid() && Desk::nameOf(i) == name) { d->click(Desk::centre(i)); return true; } return false; }
private slots:
    void cleanup() { if (d) { const auto l = d->warnings; d.reset(); QCOMPARE(l, QStringList()); } }

    void theSmallWindowSaysWhichSlideAndMovesOn()
    {
        open(brief("A", "Verse:a,b Chorus:c"), "Item { ScreenGlance { width: 344 } }", {344, 460});
        QVERIFY(!d->find("Next slide")->isEnabled());
        d->p.context.commands()->run(Command::nextSlide());
        d->settle(5);
        QCOMPARE(d->p.context.live()->slidePlace(), "Verse, 1 of 3");
        d->click("Next slide"); d->click("Next slide");
        QCOMPARE(onAir(), "c");
        QCOMPARE(d->p.context.live()->slidePlace(), "Chorus, 3 of 3");
        d->click("Previous slide");
        QCOMPARE(onAir(), "b");
        QVERIFY(d->part("OutputView") || d->part("PreviewPanel") || d->part("ScreenGlance"));
    }
    void aClickShowsAndOnlyThat()
    {
        open(brief("A", "Verse:a,b,c Chorus:d,e"));
        d->click(d->slide(1));
        QCOMPARE(onAir(), "b");
        QCOMPARE(picked(), "b");
        QCOMPARE(d->p.live.slide()->slide.id(), m->slides->list()[1].info->cue.slide()->id());
        // With Ctrl and Shift slides are chosen, and the screen stays.
        d->click(d->slide(3), Qt::LeftButton, Qt::ControlModifier);
        QCOMPARE(picked(), "b,d");
        d->click(d->slide(4), Qt::LeftButton, Qt::ShiftModifier);
        QCOMPARE(picked(), "d,e");
        QCOMPARE(onAir(), "b");
        // The ground between the slides lets go of them.
        d->click(d->slide(4) + QPointF(0, 300));
        QCOMPARE(picked(), "");
        QCOMPARE(onAir(), "b");
    }
    void slidesCanWaitForADoubleClick()
    {
        open(brief("A", "Verse:a,b"));
        m->options->setClickShows(false);
        d->click(d->slide(1));
        QCOMPARE(onAir(), "");
        QCOMPARE(picked(), "b");
        const auto at = d->slide(1);
        for (const auto t : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease, QEvent::MouseButtonPress, QEvent::MouseButtonDblClick, QEvent::MouseButtonRelease}) d->mouse(t, at);
        d->settle();
        QCOMPARE(onAir(), "b");
    }
    void aFrameChoosesSlides()
    {
        open(brief("A", "Verse:a,b,c,d,e,f"));
        const auto from = d->slide(5) + QPointF(0, 260);
        d->pull(from, d->slide(4) - QPointF(20, 0));
        QCOMPARE(picked(), "e,f");
        QCOMPARE(onAir(), "");
        d->pull(from, d->slide(5) - QPointF(10, 0), Qt::ControlModifier);
        QVERIFY(picked().contains("e"));
    }
    void keysShowSlides()
    {
        open(brief("A", "Verse:a,b,c Chorus:d,e"));
        d->key(Qt::Key_Space);
        QCOMPARE(onAir(), "a");
        d->key(Qt::Key_Right);
        QCOMPARE(onAir(), "b");
        d->key(Qt::Key_PageDown);
        QCOMPARE(onAir(), "c");
        d->key(Qt::Key_Up);
        QCOMPARE(onAir(), "b");
        d->key(Qt::Key_C, {}, "c");
        QCOMPARE(onAir(), "d");
        d->key(Qt::Key_5, {}, "5");
        QVERIFY(m->typed() == "5");
        QCOMPARE(onAir(), "d");
        d->key(Qt::Key_Return);
        QCOMPARE(onAir(), "e");
        d->key(Qt::Key_Home);
        QCOMPARE(onAir(), "a");
    }
    void aRussianKeyboardWorksToo()
    {
#ifdef Q_OS_MACOS
        QSKIP("Places of keys are told by the native code of an event, which this test cannot make here");
#endif
        open(brief("A", "Verse:a Chorus:d"));
        QKeyEvent e(QEvent::KeyPress, 0x0421, Qt::NoModifier, 0x2e, 0, 0, QString(QChar(0x0441)));
        QCoreApplication::sendEvent(&d->window, &e);
        QCOMPARE(onAir(), "d");
    }
    void keysStayWithTheWordsBeingTyped()
    {
        open(brief("A", "Verse:a,b"));
        emit m->library->focusSearch();
        d->settle();
        d->type("ab ");
        QCOMPARE(m->library->search->query(), "ab ");
        QCOMPARE(onAir(), "");
        // Esc puts the search away, and the slides have the keyboard again.
        d->key(Qt::Key_Escape);
        QCOMPARE(m->library->search->query(), "");
        d->key(Qt::Key_Space);
        QCOMPARE(onAir(), "a");
        // In another mode keys do nothing here.
        d->p.context.ui()->add("mode", "edit", "Edit", "pencil", {}, 2);
        d->p.context.ui()->setMode("edit");
        d->key(Qt::Key_Right);
        QCOMPARE(onAir(), "a");
    }
    void searchOpensTheSlide()
    {
        open(brief("Alpha", "Verse:a,river,c"));
        QVERIFY(save(brief("Beta", "Verse:x,mountain"), d->p.main() + "/Beta.pro"));
        d->p.ws.reloadLibraries();
        ready();
        emit m->library->focusSearch();
        d->settle();
        d->type("mountain");
        QTRY_VERIFY(!m->library->search->hits().isEmpty());
        d->settle();
        d->key(Qt::Key_Return);
        ready();
        QCOMPARE(m->title(), "Beta");
        QCOMPARE(picked(), "mountain");
        QCOMPARE(onAir(), "");
        d->key(Qt::Key_Return);
        QCOMPARE(onAir(), "mountain");
    }
    void nothingJumps()
    {
        open(many(60));
        m->options->setSize(200);
        d->settle();
        d->window.contentItem();
        grid()->setProperty("contentY", 700);
        d->settle();
        QVERIFY(place() == 700);
        const auto r = [&] { QVariant v; QMetaObject::invokeMethod(d->part("SlideBoard"), "rowAt", Q_RETURN_ARG(QVariant, v), Q_ARG(QVariant, 200), Q_ARG(QVariant, 300), Q_ARG(QVariant, true)); return v.toInt(); }();
        d->click(d->slide(r));
        d->fade();
        QCOMPARE(place(), 700.0);
        d->click(d->slide(r + 1));
        d->fade();
        QCOMPARE(place(), 700.0);
        // A changed name of a group, a label and a disabled slide leave the page alone.
        m->changes->setEnabled(false, {m->slides->list()[r].info->cue.id()});
        m->changes->setLabel(ProLabel{"Quiet", ProColor(0.3, 0.4, 0.5)}, {m->slides->list()[r].info->cue.id()});
        d->fade();
        QCOMPARE(place(), 700.0);
        // With another size the slide on air stays under the eye.
        const double before = d->slide(r + 1).y();
        m->options->setSize(240);
        d->fade();
        QVERIFY2(qAbs(d->slide(r + 1).y() - before) < 60, qPrintable(QString::number(d->slide(r + 1).y() - before)));
        // Arrows bring the next slide into sight when it is outside.
        for (int i = 0; i < 25; ++i) d->key(Qt::Key_Right);
        QTest::qWait(400);
        d->settle();
        const double y = d->slide(m->currentRow()).y();
        QVERIFY(y > 60 && y < 800);
    }
    void theMenuOfASlide()
    {
        open(brief("A", "Verse:a,b"));
        d->click(d->slide(1), Qt::RightButton);
        d->fade();
        QVERIFY(d->has("Show now"));
        QVERIFY(d->has("Delete slide"));
        QCOMPARE(onAir(), "");
        QVERIFY(d->click("Show now"));
        d->fade();
        QCOMPARE(onAir(), "b");
        QVERIFY(!d->has("Show now"));
        // The keyboard reaches it as well.
        d->key(Qt::Key_Menu);
        d->fade();
        QVERIFY(d->has("Show now"));
        d->key(Qt::Key_Escape);
        d->fade();
        QVERIFY(!d->has("Show now"));
        d->key(Qt::Key_Left);
        QCOMPARE(onAir(), "a");
    }
    void slidesAreDroppedBetweenOthers()
    {
        open(brief("A", "Verse:a,b,c,d"));
        m->drag->dragged = {m->slides->list()[0].id}; // as the drag that starts on a slide does
        const auto data = m->order->data({m->slides->list()[0].cueID()});
        // On the right half of the third one: behind it.
        QVERIFY(d->drop(data.get(), d->slide(2) + QPointF(60, 0)));
        ready();
        QCOMPARE(shown(), "b,c,a,d");
        m->document()->undo();
        ready();
        QCOMPARE(shown(), "a,b,c,d");
        // With Ctrl a copy lands there.
        m->drag->dragged = {m->slides->list()[0].id};
        QVERIFY(d->drop(data.get(), d->slide(2) - QPointF(60, 0), Qt::CopyAction));
        ready();
        QCOMPARE(shown(), "a,b,a,c,d");
        m->document()->undo();
        ready();
        // Leaving the page takes the mark away and changes nothing.
        m->drag->dragged = {m->slides->list()[3].id};
        const auto again = m->order->data({m->slides->list()[3].cueID()});
        QVERIFY(d->drop(again.get(), d->slide(0) - QPointF(60, 0), Qt::MoveAction, true));
        d->leave();
        QCOMPARE(shown(), "a,b,c,d");
    }
    void filesDroppedOnASlideBecomeItsPicture()
    {
        open(brief("A", "Verse:a,b"));
        const QString file = picture(d->p.folder.path() + "/dawn.png");
        QMimeData data;
        data.setUrls({QUrl::fromLocalFile(file)});
        QVERIFY(d->drop(&data, d->slide(1), Qt::CopyAction));
        ready();
        QTRY_VERIFY(!reread(m->document()->content()).cues[1].actions().isEmpty());
        const auto cues = m->document()->content().cues;
        const auto has = [](const ProCue &c) { for (const auto &a : c.actions()) if (a.media()) return true; return false; };
        QVERIFY(!has(cues[0]) && has(cues[1]));
        QVERIFY(QFile::exists(file));
        // Something the page does not take is refused.
        QMimeData words;
        words.setText("words");
        QVERIFY(!d->drop(&words, d->slide(0), Qt::CopyAction, true));
    }
    void theSidebarOpensAndPlans()
    {
        open(brief("A", "Verse:a,b"));
        QVERIFY(save(brief("B", "Verse:x"), d->p.main() + "/B.pro"));
        d->p.ws.reloadLibraries();
        auto *lib = m->library;
        const auto list = lib->plans->add("Plan");
        lib->setSource(LibraryModel::Source::library(d->p.main()));
        ready();
        QVERIFY(row("B"));
        ready();
        QCOMPARE(m->title(), "B");
        // Files dropped on the list of a playlist are added to it.
        lib->setSource(LibraryModel::Source::playlist(list));
        ready();
        QMimeData data;
        data.setUrls({QUrl::fromLocalFile(d->p.main() + "/A.pro"), QUrl::fromLocalFile(d->p.main() + "/B.pro")});
        QVERIFY(d->drop(&data, {150, 600}, Qt::CopyAction));
        ready();
        QCOMPARE(d->p.ws.playlists.items()[0].items.size(), 2);
        QVERIFY(d->has("A"));
        QVERIFY(row("A"));
        ready();
        QCOMPARE(m->title(), "A");
        // From the last slide on to the next song of the playlist.
        d->key(Qt::Key_Space);
        d->key(Qt::Key_Space);
        QCOMPARE(onAir(), "b");
        d->key(Qt::Key_Space);
        ready();
        QCOMPARE(m->title(), "B");
        QCOMPARE(onAir(), "x");
    }
    /// Delete is meant for what was clicked last: a slide, an entry, a song, a playlist.
    void deleteTakesWhatWasClickedLast()
    {
        open(brief("A", "Verse:a,b"));
        QVERIFY(save(brief("B", "Verse:x,y"), d->p.main() + "/B.pro"));
        d->p.ws.reloadLibraries();
        auto *lib = m->library;
        const auto list = lib->plans->add("Plan");
        lib->plans->insert(QStringList{d->p.main() + "/A.pro", d->p.main() + "/B.pro"}, list);
        lib->setSource(LibraryModel::Source::playlist(list));
        ready();
        const auto entries = [&] { const auto *p = lib->plans->find(list); return p ? int(p->items.size()) : -1; };
        QVERIFY(row("B"));
        ready();
        QCOMPARE(shown(), "x,y");
        d->click(d->slide(0));
        d->key(Qt::Key_Delete);
        ready();
        QCOMPARE(shown(), "y");
        QCOMPARE(entries(), 2);
        QVERIFY(row("B, on air"));
        ready();
        d->key(Qt::Key_Delete);
        ready();
        QCOMPARE(entries(), 1);
        QCOMPARE(shown(), "y");
        d->key(Qt::Key_Z, Qt::ControlModifier);
        ready();
        if (entries() == 1) d->p.context.ui()->trigger("Ctrl+Z", false); // the keys of the menus belong to the app around these pages
        ready();
        QCOMPARE(entries(), 2);
        // The playlist itself is asked about.
        QVERIFY(row("Plan"));
        ready();
        d->key(Qt::Key_Delete);
        QVERIFY(m->questions->sheet().kind != Sheet::Kind::None);
        QVERIFY(m->questions->sheet().title.contains("Plan"));
        m->questions->dismiss();
        d->fade();
        QCOMPARE(entries(), 2);
        // A song in a library.
        lib->setSource(LibraryModel::Source::library(d->p.main()));
        ready();
        QVERIFY(row("A"));
        ready();
        d->key(Qt::Key_Delete);
        QVERIFY(m->questions->sheet().title.contains(QStringLiteral("“A”")));
        m->questions->dismiss();
        d->fade();
        QCOMPARE(shown(), "a,b");
        // And with the keyboard, in the list itself.
        lib->setSource(LibraryModel::Source::playlist(list));
        ready();
        auto *rows = d->find("Plan");
        for (auto *i : d->visible()) if (i->property("takesKeys").isValid() && i->property("count").toInt() == 2) rows = i;
        rows->setProperty("currentIndex", 1);
        rows->forceActiveFocus(Qt::TabFocusReason);
        d->key(Qt::Key_Up);
        QCOMPARE(rows->property("currentIndex").toInt(), 0);
        QCOMPARE(onAir(), "x");
        d->key(Qt::Key_Delete);
        ready();
        QCOMPARE(entries(), 1);
        QCOMPARE(lib->plans->find(list)->items[0].name, "B");
    }
    /// The cross empties a field and leaves the caret in it; Esc puts it away.
    void fieldsAreEmptied()
    {
        open(brief("Alpha", "Verse:a,river"));
        d->p.ws.reloadLibraries();
        ready();
        emit m->library->focusSearch();
        d->settle();
        d->type("river");
        ready();
        QVERIFY(d->click("Clear search"));
        ready();
        QCOMPARE(m->library->search->query(), "");
        d->type("x");
        QCOMPARE(m->library->search->query(), "x");
        d->key(Qt::Key_Escape);
        ready();
        emit m->library->focusFilter();
        d->settle();
        d->type("z");
        QCOMPARE(m->library->filter(), "z");
        d->key(Qt::Key_Escape);
        QCOMPARE(m->library->filter(), "");
        d->key(Qt::Key_Space);
        QCOMPARE(onAir(), "a");
    }
    /// A name that does not fit is told in full.
    void longNamesAreToldInFull()
    {
        const QString name = "A very long name of a song that will never fit into the narrow sidebar of this window";
        open(brief(name, "Verse:a"));
        m->library->refresh();
        ready();
        auto *r = d->find(name);
        QVERIFY(r);
        d->mouse(QEvent::MouseMove, Desk::centre(r), Qt::NoButton);
        QTest::qWait(700);
        d->settle();
        const auto told = [&] { for (auto *i : d->visible()) if (i->property("text").toString() == name && !i->property("truncated").toBool()) return true; return false; };
        QVERIFY(told());
        d->mouse(QEvent::MouseMove, {900, 700}, Qt::NoButton);
        d->fade();
        QVERIFY(!told());
    }
    /// What cannot do anything now is grey.
    void menuItemsThatCannotDoAnythingAreGrey()
    {
        d.reset();
        d = std::make_unique<Desk>(Desk::whole(), QSize(1440, 860));
        m = d->m;
        const auto grey = [&] {
            QStringList l;
            for (const auto &x : d->p.context.ui()->menuItems()) if (x.isEnabled && !x.isEnabled()) l.append(x.title);
            return l;
        };
        for (const auto &t : {"Rename presentation…", "Save a copy", "Add slide", "Delete slides", "Show selected slide", "Edit arrangements", "Quick edit", "Undo", "Pause or resume auto-advance"}) QVERIFY2(grey().contains(QString::fromUtf8(t)), t);
        d->p.open(brief("A", "Verse:a,b"));
        ready();
        m->selection->set({});
        for (const auto &t : {"Rename presentation…", "Save a copy", "Add slide", "Show selected slide", "Edit arrangements"}) QVERIFY2(!grey().contains(QString::fromUtf8(t)), t);
        QVERIFY(grey().contains("Delete slides"));
        d->click(d->slide(0));
        QVERIFY(!grey().contains("Delete slides"));
        m->library->setSource(LibraryModel::Source::library(d->p.main()));
        QVERIFY(!grey().contains("Filter library by name"));
        m->library->plans->add("Plan");
        QVERIFY(grey().contains("Filter library by name"));
    }
    void theFilterOfALibrary()
    {
        open(brief("Alpha", "Verse:a"));
        QVERIFY(save(brief("Beta", "Verse:x"), d->p.main() + "/Beta.pro"));
        d->p.ws.reloadLibraries();
        m->library->setSource(LibraryModel::Source::library(d->p.main()));
        ready();
        emit m->library->focusFilter();
        d->settle();
        d->type("bet");
        ready();
        QTRY_COMPARE(m->library->rows->rowCount(), 1);
        d->settle();
        QVERIFY(d->has("Beta"));
        d->key(Qt::Key_Return);
        ready();
        QCOMPARE(m->title(), "Beta");
        d->key(Qt::Key_Space);
        QCOMPARE(onAir(), "x");
    }
    void questions()
    {
        open(brief("A", "Verse:a,b"));
        QString named;
        m->questions->present(Sheet::ask("Rename", "Old", "Rename", [&](const QString &s) { named = s; }));
        d->fade();
        // The old name is selected: typing replaces it.
        d->type("new");
        QCOMPARE(onAir(), "");
        d->key(Qt::Key_Return);
        d->fade();
        QCOMPARE(named, "new");
        QVERIFY(m->questions->sheet().kind == Sheet::Kind::None);
        bool sure = false;
        m->questions->present(Sheet::sure("Sure?", "It goes away.", "Remove", [&] { sure = true; }));
        d->fade();
        d->key(Qt::Key_Escape);
        d->fade();
        QVERIFY(!sure && m->questions->sheet().kind == Sheet::Kind::None);
        m->questions->present(Sheet::sure("Sure?", "It goes away.", "Remove", [&] { sure = true; }));
        d->fade();
        d->key(Qt::Key_Return);
        d->fade();
        QVERIFY(sure);
        // The slides have the keyboard again.
        d->key(Qt::Key_Space);
        QCOMPARE(onAir(), "a");
    }
    void aNewPresentation()
    {
        open(brief("A", "Verse:a"));
        m->library->libraries->newPresentation();
        d->fade();
        d->key(Qt::Key_Return); // without a name nothing happens
        QVERIFY(m->questions->sheet().kind == Sheet::Kind::NewPresentation);
        d->type("fresh");
        d->key(Qt::Key_Return);
        d->fade();
        ready();
        QCOMPARE(m->title(), "fresh");
        QVERIFY(QFile::exists(d->p.main() + "/fresh.pro"));
        QCOMPARE(m->slides->count(), 1);
    }
    void aHotKeyIsPressedNotTyped()
    {
        open(brief("A", "Verse:a,b"));
        const Cues ids{m->slides->list()[1].info->cue.id()};
        m->questions->present(Sheet::hotKey("Key", std::nullopt, [&](std::optional<int> k) { m->changes->setHotKey(k, ids); }));
        d->fade();
        d->key(Qt::Key_Q, {}, "q");
        QCOMPARE(onAir(), "");
        QVERIFY(d->click("Set key"));
        d->fade();
        d->key(Qt::Key_Q, {}, "q");
        QCOMPARE(onAir(), "b");
    }
    void arrangements()
    {
        open(brief("A", "Verse:a Chorus:b Ending:c"));
        m->arrangements->setOpen(true);
        d->settle();
        QVERIFY(d->click("New"));
        d->fade();
        if (m->questions->sheet().kind != Sheet::Kind::None) { d->type("short"); d->key(Qt::Key_Return); d->fade(); }
        ready();
        QVERIFY(m->arrangements->id());
        const int before = m->slides->count();
        QVERIFY(d->click(QStringLiteral("Add “Chorus” at the end")));
        ready();
        QCOMPARE(m->slides->count(), before + 1);
        QVERIFY(d->click("Remove Chorus"));
        ready();
        QCOMPARE(m->slides->count(), before);
    }
    void theLengthOfTheTransitionIsTyped()
    {
        open(brief("A", "Verse:a,b"));
        m->options->change([](ShowOptions &o) { o.transition = {Transition::Kind::Dissolve, 1}; });
        d->settle();
        const QString field = QStringLiteral("Transition between slides: how long");
        for (const auto &[words, seconds] : {std::pair{"5", 5.0}, {"7", 7.0}, {"1,25", 1.25}}) {
            QVERIFY(d->click(field));
            d->type(QString::fromLatin1(words));
            d->key(Qt::Key_Return);
            QCOMPARE(m->options->now().transition.duration, seconds);
            QCOMPARE(m->options->now().transition.kind, Transition::Kind::Dissolve);
            QCOMPARE(d->p.live.slideTransition().duration, seconds);
        }
        // The digits were for the field: no slide was asked for with them.
        QCOMPARE(m->typed(), "");
        QCOMPARE(onAir(), "");
        m->options->change([](ShowOptions &o) { o.transition = {Transition::Kind::Cut, 0}; });
        d->settle();
        QVERIFY(!d->has(field));
    }
    /// The page is never narrower than this between its neighbours.
    void theFooterFitsIntoTheSmallestWindow()
    {
        open(brief("A", "Verse:a,b,c,d"), "Item { ShowMode { anchors.fill: parent; focus: true } }", {420, 600});
        m->options->change([](ShowOptions &o) { o.transition = {Transition::Kind::Dissolve, 12.25}; });
        const auto isWhole = [&] {
            d->settle(20);
            QList<QQuickItem *> parts;
            auto *footer = d->part("ShowFooter");
            // Buttons, the field and words that stand by themselves.
            const std::function<void(QQuickItem *)> gather = [&](QQuickItem *i) {
                if (!i->isVisible()) return;
                if (i->inherits("QQuickAbstractButton") || i->inherits("QQuickTextInput") || i->inherits("QQuickText")) parts.append(i); else for (auto *c : i->childItems()) gather(c);
            };
            gather(footer);
            double end = 0;
            for (auto *i : std::as_const(parts)) {
                const double x = i->mapToItem(footer, QPointF()).x();
                if (x < end || i->width() < (i->inherits("QQuickText") ? 1 : 28) || x + i->width() > footer->width()) { qWarning("%s stands at %.0f to %.0f, after %.0f", qPrintable(Desk::nameOf(i)), x, x + i->width(), end); return false; }
                end = x + i->width();
            }
            return parts.size() > 3;
        };
        QVERIFY(isWhole());
        m->changes->setAdvance(12.5, std::nullopt, false);
        m->show(m->slides->list()[0]);
        m->selection->selectAll();
        QVERIFY(m->clock->isRunning());
        QVERIFY(isWhole());
        m->setTyped("12");
        QVERIFY(isWhole());
        m->clock->setPaused(true);
        QVERIFY(isWhole());
        m->setTyped({});
        QVERIFY(isWhole());
        m->clock->setPaused(false);
        m->changes->setAdvance(std::nullopt, std::nullopt, false);
        d->p.context.commands()->run(Command::clear(OutputLayer::Slide));
        QVERIFY(isWhole());
    }
    void clearing()
    {
        open(brief("A", "Verse:a,b"));
        d->click(d->slide(0));
        QCOMPARE(onAir(), "a");
        QVERIFY(d->click("Clear slide") || d->click("Clear slides"));
        QCOMPARE(onAir(), "");
        d->click(d->slide(1));
        QVERIFY(d->click("Clear everything"));
        QCOMPARE(onAir(), "");
    }
    void menuShortcutsDoNotClash()
    {
        open(brief("A", "Verse:a"));
        QStringList seen;
        int clears = 0;
        for (const auto &i : d->p.context.ui()->menuItems()) {
            if (!i.key.isValid()) continue;
            const QString s = i.key.title();
            QVERIFY2(!seen.contains(s), qPrintable(s + " " + i.title));
            seen.append(s);
            if (s.startsWith('F') && s.size() == 2 && s[1].isDigit()) ++clears;
        }
        QCOMPARE(clears, 7);
    }
    void quickEditKnowsWhereTheSlideIs()
    {
        open(brief("A", "Verse:a,b,c"));
        QString cue;
        QRectF at, room;
        QQuickWindow *in = nullptr;
        d->p.context.quickEdit = [&](const QString &c, PresentationDocument *, const QRectF &p, const QRectF &r, QQuickWindow *w) { cue = c; at = p; room = r; in = w; };
        m->selection->select(m->slides->list()[2].id);
        m->quickEdit();
        QTRY_VERIFY(!cue.isEmpty());
        QCOMPARE(cue, m->slides->list()[2].info->cue.id());
        QVERIFY(at.contains(d->slide(2)) && room.contains(at));
        QCOMPARE(in, &d->window);
    }
    void announcementsHaveTheirOwnLayer()
    {
        auto p = brief("Notice", "Verse:n,o");
        p.setAnnouncement(true);
        open(brief("A", "Verse:a,b"));
        d->click(d->slide(0));
        d->p.open(p);
        ready();
        d->click(d->slide(1));
        QCOMPARE(onAir(), "a");
        QCOMPARE(d->p.announced(), "o");
        d->key(Qt::Key_Left);
        QCOMPARE(d->p.announced(), "n");
        QCOMPARE(onAir(), "a");
    }
    void problemsAreTold()
    {
        open(brief("A", "Verse:a,b"));
        QVERIFY(!d->has("Reload"));
        auto o = m->document()->content();
        m->changes->setEnabled(false, {m->slides->list()[0].info->cue.id()});
        o.setName("other");
        QVERIFY(save(o, m->document()->path()));
        { QFile f(m->document()->path()); QVERIFY(f.open(QIODevice::ReadWrite)); f.setFileTime(QDateTime::currentDateTime().addSecs(9), QFileDevice::FileModificationTime); }
        m->document()->save();
        d->settle();
        QVERIFY(d->click("Reload"));
        ready();
        QVERIFY(!d->has("Reload"));
        QVERIFY(m->slides->list()[0].info->isEnabled);
    }
    /// The Mac app has 120 and 60 milliseconds for the same; a page of cells is drawn beside it here.
    void aLongPresentationStaysQuick()
    {
        QList<Part> parts;
        for (int g = 0; g < 60; ++g) { QStringList l; for (int i = 0; i < 5; ++i) l.append(QStringLiteral("line %1 of %2").arg(i).arg(g)); parts.append({g % 2 ? "Chorus" : "Verse", l}); }
        open(song("Long", parts));
        QCOMPARE(m->slides->count(), 300);
        QElapsedTimer t;
        double worstShow = 0, worstEdit = 0;
        for (int i = 10; i < 20; ++i) { const auto e = m->slides->list()[i]; t.start(); m->show(e); QCoreApplication::processEvents(); worstShow = qMax(worstShow, t.nsecsElapsed() / 1e6); }
        for (int i = 0; i < 5; ++i) { const auto id = m->slides->list()[i * 3].info->cue.id(); t.start(); m->changes->setEnabled(i % 2, {id}); QCoreApplication::processEvents(); worstEdit = qMax(worstEdit, t.nsecsElapsed() / 1e6); }
        qInfo("300 slides: showing %.1f ms, changing one %.1f ms", worstShow, worstEdit);
        QVERIFY(worstShow < 60);
        QVERIFY(worstEdit < 120);
    }
};
AMVON_TEST(PageTests)
#include "PageTests.moc"
