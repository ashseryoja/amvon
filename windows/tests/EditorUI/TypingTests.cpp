#include "Desk.h"
#include <QInputMethodEvent>
#include <QSignalSpy>

/// Words typed on the canvas, by keys, input methods, mouse and clipboard.
class TypingTests : public QObject {
    Q_OBJECT
    static constexpr auto ctrl = Qt::ControlModifier;
    static constexpr auto shift = Qt::ShiftModifier;
    static QString words(const Desk &d, int object = 0) { return RichText::plain(d.slide().elements()[object]); }
    static void compose(QQuickItem *c, const QString &preedit, const QString &commit = {}, int cursor = -1)
    {
        QList<QInputMethodEvent::Attribute> a;
        if (cursor >= 0) a.append({QInputMethodEvent::Cursor, cursor, 1, {}});
        QInputMethodEvent e(preedit, a);
        if (!commit.isEmpty()) e.setCommitString(commit);
        QCoreApplication::sendEvent(c, &e);
    }
private slots:
    void keepsStylesAndIsOneStep()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        const QString id = e->elements()[0].id();
        click(c, {900, 480}, 2);
        QVERIFY(e->typing()); QVERIFY(c->property("cursorPosition").isValid());
        e->typing()->select(0, 7);
        QVERIFY(e->typing()->isPart());
        e->style("Colour", [](TextStyle &s) { s.character.color = ProColor(1, 0, 0); });
        key(c, Qt::Key_End, ctrl); type(c, " and far");
        QCOMPARE(d.changes(), 0);
        key(c, Qt::Key_Escape);
        QVERIFY(!e->typing()); QVERIFY(!c->property("cursorPosition").isValid());
        const auto t = RichText::styled(*element(d.slide(), id));
        QCOMPARE(t.text, "Morning light\nover the hills and far");
        QVERIFY(t.styleAt(2).character.color == ProColor(1, 0, 0)); QVERIFY(t.styleAt(12).character.color == ProColor::white());
        QCOMPARE(t.styleAt(30).character.size, 96); QCOMPARE(element(d.slide(), id)->raw.string(66), "future element");
        QCOMPARE(d.changes(), 1); QCOMPARE(d.doc->undoName(), "Edit text");
        d.doc->undo(); QCOMPARE(words(d), "Morning light\nover the hills");
    }
    void movesByLettersWordsLinesAndParagraphs()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        e->beginTyping(e->elements()[0].id());
        auto *t = e->typing();
        const auto at = [&] { return t->caret(); };
        key(c, Qt::Key_Home, ctrl); QCOMPARE(at(), 0);
        key(c, Qt::Key_Right); QCOMPARE(at(), 1); key(c, Qt::Key_Right, ctrl); QCOMPARE(at(), 8); key(c, Qt::Key_End); QCOMPARE(at(), 13);
        key(c, Qt::Key_Right); QCOMPARE(at(), 14); key(c, Qt::Key_Left, ctrl); QCOMPARE(at(), 13); key(c, Qt::Key_Left, ctrl); QCOMPARE(at(), 8);
        key(c, Qt::Key_Home); QCOMPARE(at(), 0); key(c, Qt::Key_Down); QVERIFY(at() >= 14);
        key(c, Qt::Key_Up); QVERIFY(at() < 5); key(c, Qt::Key_Down, ctrl); QCOMPARE(at(), 14); key(c, Qt::Key_End, ctrl); QCOMPARE(at(), 28);
        key(c, Qt::Key_Left, ctrl | shift); QCOMPARE(t->text().text.mid(t->selectionStart(), t->selectionLength()), "hills");
        key(c, Qt::Key_Left); QCOMPARE(at(), 23); QVERIFY(!t->hasSelection());
        key(c, Qt::Key_A, ctrl); QCOMPARE(t->selectionLength(), 28); QCOMPARE(c->selectedText().size(), 28);
    }
    void deletesLettersAndWords()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        e->beginTyping(e->elements()[1].id());
        auto *t = e->typing();
        key(c, Qt::Key_Backspace); QCOMPARE(t->text().text, "second line ");
        key(c, Qt::Key_Backspace, ctrl); QCOMPARE(t->text().text, "second ");
        key(c, Qt::Key_Home); key(c, Qt::Key_Delete); QCOMPARE(t->text().text, "econd ");
        key(c, Qt::Key_Delete, ctrl); QCOMPARE(t->text().text, "");
        type(c, "New"); e->endTyping();
        // Words typed into an emptied box look like those before.
        QCOMPARE(words(d, 1), "New"); QCOMPARE(RichText::styled(d.slide().elements()[1]).styleAt(0).character.size, 48);
    }
    void lettersBeyondTheBasicPlaneAreWhole()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        e->beginTyping(e->elements()[1].id(), true);
        const QString family = QString::fromUtf8("\U0001F468\u200D\U0001F469\u200D\U0001F467"), clef = QString::fromUtf8("\U0001D11E");
        QKeyEvent k(QEvent::KeyPress, 0, {}, family); QCoreApplication::sendEvent(c, &k);
        type(c, "a"); compose(c, {}, clef);
        QCOMPARE(e->typing()->text().text, family + "a" + clef);
        key(c, Qt::Key_Left); QCOMPARE(e->typing()->caret(), family.size() + 1);
        key(c, Qt::Key_Delete); key(c, Qt::Key_Backspace); QCOMPARE(e->typing()->text().text, family);
        key(c, Qt::Key_Left); QCOMPARE(e->typing()->caret(), 0); key(c, Qt::Key_Right);
        key(c, Qt::Key_Backspace); QCOMPARE(e->typing()->text().text, "");
    }
    void inputMethodsComposeInPlace()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        e->beginTyping(e->elements()[1].id(), true);
        QVERIFY(c->flags() & QQuickItem::ItemAcceptsInputMethod);
        compose(c, QString::fromUtf8("に"), {}, 1); compose(c, QString::fromUtf8("にほ"), {}, 2);
        // What is being composed is seen, not stored.
        QCOMPARE(e->typing()->shown().text, QString::fromUtf8("にほ")); QCOMPARE(e->typing()->text().text, ""); QCOMPARE(e->typing()->caretShown(), 2);
        QVERIFY(e->typing()->shown().styleAt(0).character.underline);
        compose(c, {}, QString::fromUtf8("日本"));
        QCOMPARE(e->typing()->text().text, QString::fromUtf8("日本")); QCOMPARE(e->typing()->caret(), 2);
        QInputMethodQueryEvent q(Qt::ImEnabled | Qt::ImCursorRectangle | Qt::ImSurroundingText | Qt::ImCursorPosition);
        QCoreApplication::sendEvent(c, &q);
        QVERIFY(q.value(Qt::ImEnabled).toBool()); QCOMPARE(q.value(Qt::ImSurroundingText).toString(), QString::fromUtf8("日本")); QCOMPARE(q.value(Qt::ImCursorPosition).toInt(), 2);
        QVERIFY(c->slideRect().contains(q.value(Qt::ImCursorRectangle).toRectF().center()));
        // An input method may take letters back and give others.
        QInputMethodEvent r; r.setCommitString(QString::fromUtf8("語"), -1, 1); QCoreApplication::sendEvent(c, &r);
        QCOMPARE(e->typing()->text().text, QString::fromUtf8("日語"));
        e->endTyping(); QCOMPARE(words(d, 1), QString::fromUtf8("日語"));
        QVERIFY(!(c->flags() & QQuickItem::ItemAcceptsInputMethod));
    }
    void mouseChoosesLettersWordsAndParagraphs()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        e->beginTyping(e->elements()[0].id());
        auto *t = e->typing();
        const auto view = [&](int at) { const auto r = t->layout().layout.cursorAt(at); return r.center(); };
        const auto press = [&](const QPointF &p, ulong time, QEvent::Type kind = QEvent::MouseButtonPress, Qt::KeyboardModifiers m = {}) {
            QMouseEvent x(kind, c->toView(p), c->toView(p), c->toView(p), Qt::LeftButton, kind == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, m);
            x.setTimestamp(time);
            QCoreApplication::sendEvent(c, &x);
        };
        const QPointF in = view(16) + QPointF(4, 0);
        press(in, 10000); press(in, 10010, QEvent::MouseButtonRelease); QCOMPARE(t->caret(), 16); QVERIFY(!t->hasSelection());
        press(in, 10100); press(in, 10110, QEvent::MouseButtonRelease); QCOMPARE(c->selectedText(), "over");
        press(in, 10200); press(in, 10210, QEvent::MouseButtonRelease); QCOMPARE(c->selectedText(), "over the hills");
        press(view(14), 20000); press(view(18), 20050, QEvent::MouseMove); press(view(18), 20060, QEvent::MouseButtonRelease); QCOMPARE(c->selectedText(), "over");
        press(view(22), 30000, QEvent::MouseButtonPress, shift); press(view(22), 30010, QEvent::MouseButtonRelease); QCOMPARE(c->selectedText(), "over the");
        // Whole words while dragging after a double click.
        press(in, 40000); press(in, 40010, QEvent::MouseButtonRelease); press(in, 40050); press(view(20), 40100, QEvent::MouseMove); press(view(20), 40110, QEvent::MouseButtonRelease); QCOMPARE(c->selectedText(), "over the");
        press({30, 30}, 50000); press({30, 30}, 50010, QEvent::MouseButtonRelease); QVERIFY(!e->typing());
    }
    void clipboardCarriesWordsAndLooks()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        e->beginTyping(e->elements()[0].id());
        e->typing()->select(0, 7);
        key(c, Qt::Key_X, ctrl);
        QCOMPARE(d.board->text(), "Morning"); QVERIFY(RichText::parse(d.board->data("text/rtf")).text == u"Morning"); QCOMPARE(e->typing()->text().text, " light\nover the hills");
        // From Word: its words, in the look of the place.
        d.board.reset(new QMimeData); d.board->setText("Two\r\nlines"); d.board->setData("text/rtf", "{\\rtf1\\ansi{\\fonttbl\\f0 Times New Roman;}\\f0\\fs24 Two\\par lines}");
        key(c, Qt::Key_V, ctrl);
        QCOMPARE(e->typing()->text().text, "Two\nlines light\nover the hills"); QCOMPARE(e->typing()->text().styleAt(1).character.size, 96); QCOMPARE(e->typing()->text().styleAt(1).character.font, "ArialMT");
        key(c, Qt::Key_Z, ctrl); QCOMPARE(e->typing()->text().text, " light\nover the hills");
        key(c, Qt::Key_Z, ctrl); QCOMPARE(e->typing()->text().text, "Morning light\nover the hills");
        key(c, Qt::Key_Y, ctrl); QCOMPARE(e->typing()->text().text, " light\nover the hills");
        QCOMPARE(d.changes(), 0);
    }
    void undoGoesFromTheWordsToThePresentation()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        pull(c, {900, 400}, {1000, 450});
        e->beginTyping(e->elements()[1].id());
        type(c, "abc"); key(c, Qt::Key_Return); type(c, "def");
        key(c, Qt::Key_Z, ctrl); QCOMPARE(e->typing()->text().text, "second line 1abc\n");
        key(c, Qt::Key_Z, ctrl); key(c, Qt::Key_Z, ctrl); QCOMPARE(e->typing()->text().text, "second line 1");
        // Nothing typed is left, so the step before the typing goes.
        key(c, Qt::Key_Z, ctrl); QCOMPARE(d.slide().elements()[0].frame().x, 160); QCOMPARE(d.changes(), 0);
        key(c, Qt::Key_Y, ctrl); QCOMPARE(e->typing() ? e->typing()->text().text : QString("ended"), "second line 1abc");
    }
    void savedPausesDoNotLeaveStepsBehind()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        e->beginTyping(e->elements()[1].id());
        type(c, "!"); e->typing()->save();
        QCOMPARE(words(d, 1), "second line 1!"); QVERIFY(e->typing()); QCOMPARE(d.changes(), 1);
        key(c, Qt::Key_Z, ctrl); e->typing()->save();
        QCOMPARE(words(d, 1), "second line 1"); QCOMPARE(d.changes(), 0); QVERIFY(e->typing());
        // Someone else changes the words: what is typed gives way.
        d.doc->edit("other", [&](ProPresentation &p) { auto s = *p.cues[0].slide(); editElement(s, s.elements()[1].id(), [](ProElement &x) { RichText("elsewhere", RichText::baseStyle(x)).store(x); }); p.cues[0].setSlide(s); });
        QVERIFY(!e->typing());
    }
    void rightToLeftTextMovesTheWayItLooks()
    {
        Desk d;
        auto *e = d.editor(); auto *c = d.canvas(e);
        const QString hebrew = QString::fromUtf8("שלום עולם");
        d.doc->edit("x", [&](ProPresentation &p) { auto s = *p.cues[0].slide(); editElement(s, s.elements()[1].id(), [&](ProElement &x) { RichText(hebrew, RichText::baseStyle(x)).store(x); }); p.cues[0].setSlide(s); });
        e->beginTyping(e->elements()[1].id());
        auto *t = e->typing();
        key(c, Qt::Key_Home, ctrl); QCOMPARE(t->caret(), 0);
        const double x = t->layout().layout.cursorAt(0).x();
        key(c, Qt::Key_Left); QCOMPARE(t->caret(), 1); QVERIFY(t->layout().layout.cursorAt(1).x() < x);
        key(c, Qt::Key_Right); QCOMPARE(t->caret(), 0);
        key(c, Qt::Key_Left, ctrl); QCOMPARE(t->caret(), 5);
    }
    void typedWordsStandWhereTheSlideDrawsThem()
    {
        // The same letters at the same places: with and without the caret in them the picture is the same.
        for (const int variant : {0, 1, 2, 3}) {
            Desk d;
            auto *e = d.editor();
            d.doc->edit("x", [&](ProPresentation &p) {
                auto s = *p.cues[0].slide();
                editElement(s, s.elements()[0].id(), [&](ProElement &x) {
                    if (variant == 1) { x.setRotation(12); x.setVerticalAlignment(ProElement::VerticalAlignment::Bottom); setMargins(x, {40, 10, 5, 20}); }
                    if (variant == 2) { x.setTextScaling(ProElement::Scaling::FontUp); auto t = RichText::styled(x); t.apply(0, t.length(), [](TextStyle &y) { y.character.caps = ProElement::Capitalization::AllCaps; }); t.store(x); }
                    if (variant == 3) { x.setTextScaling(ProElement::Scaling::FontDown); x.setFrame({160, 340, 700, 120}); }
                });
                s.setElements({s.elements()[0]});
                p.cues[0].setSlide(s);
            });
            auto *c = d.canvas(e, {1000, 640});
            c->options()->setShowsRulers(false);
            c->zoom(0.5);
            const auto idle = c->snapshot(1);
            e->beginTyping(e->elements()[0].id());
            const auto typing = c->snapshot(1);
            // Every line at the same place, to a tenth of a point of the slide.
            const auto asDrawn = TextLayout(d.slide().elements()[0]).lines(), asTyped = e->typing()->layout().layout.lines();
            QCOMPARE(asTyped.size(), asDrawn.size());
            for (int i = 0; i < asDrawn.size(); ++i) { NEAR(asTyped[i].rect.left(), asDrawn[i].rect.left(), 0.1); NEAR(asTyped[i].rect.right(), asDrawn[i].rect.right(), 0.1); NEAR(asTyped[i].baseline, asDrawn[i].baseline, 0.1); }
            if (const auto dir = qEnvironmentVariable("AMVON_PICTURES"); !dir.isEmpty()) { idle.save(dir + QStringLiteral("/idle-%1.png").arg(variant)); typing.save(dir + QStringLiteral("/typing-%1.png").arg(variant)); }
            int far = 0;
            const QRect r = c->slideRect().toRect().adjusted(4, 4, -4, -4);
            for (int y = r.top(); y < r.bottom(); ++y) for (int x = r.left(); x < r.right(); ++x) { const int a = qGray(idle.pixel(x, y)), b = qGray(typing.pixel(x, y)); if ((a > 200) != (b > 200) && qAbs(a - b) > 120) ++far; }
            // The dashed frame of the object being typed in is about 1700 points long.
            QVERIFY2(far < 1500, qPrintable(QStringLiteral("variant %1: %2 points differ").arg(variant).arg(far)));
        }
    }
    void stylesOfTheChosenLetters()
    {
        Desk d;
        auto *e = d.editor(); d.canvas(e);
        e->beginTyping(e->elements()[0].id());
        e->typing()->select(0, 7);
        QVERIFY(commands::run(KeyShortcut("Ctrl+B"), e)); QVERIFY(commands::run(KeyShortcut("Ctrl+U"), e));
        // Alignment belongs to the whole paragraph.
        e->style("Alignment", [](TextStyle &s) { s.paragraph.alignment = ProElement::Alignment::Left; }, true);
        QVERIFY(!commands::run(QStringLiteral("Duplicate"), e));
        e->endTyping();
        const auto t = RichText::styled(d.slide().elements()[0]);
        QVERIFY(letters::isBold(t.styleAt(3))); QVERIFY(!letters::isBold(t.styleAt(9))); QCOMPARE(t.styleAt(3).character.underline, 1);
        QCOMPARE(t.styleAt(10).paragraph.alignment, ProElement::Alignment::Left); QCOMPARE(t.styleAt(20).paragraph.alignment, ProElement::Alignment::Center);
        QCOMPARE(d.changes(), 1);
    }
    void retypingKeepsLooks()
    {
        TextStyle a, b; a.character.size = 30; b.character.size = 20;
        RichText t("Loud here", a); t.append(RichText(" and soft", b));
        auto r = retyped(t, "Loud here! and soft", a); r = retyped(r, "Loud here! and soft again", a);
        QCOMPARE(r.text, "Loud here! and soft again"); QCOMPARE(r.styleAt(9).character.size, 30); QCOMPARE(r.styleAt(22).character.size, 20);
        const QString one = QString::fromUtf8("\U0001F600"), two = QString::fromUtf8("\U0001F601");
        QCOMPARE(retyped(RichText(one, a), two, a).text, two); QCOMPARE(retyped(RichText(), "x", b).styleAt(0).character.size, 20);
    }
};
AMVON_TEST(TypingTests)
#include "TypingTests.moc"
