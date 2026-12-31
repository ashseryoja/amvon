#include "Desk.h"
#include "Render/SlideRenderer.h"

using namespace amvon;
using namespace amvon::tests;
using namespace Qt::StringLiterals;

/// Several places gathered for the clipboard, and what of them arrives in a song.
class BiblePickTests : public QObject {
    Q_OBJECT
    using Entry = BibleFields::Entry;
    static BiblePlace spot(int a, int b, int chapter = 3, const QString &book = u"JHN"_s) { return BiblePlace{book, chapter, a, b}; }
    static std::pair<std::optional<SlideClip>, QString> taken(Desk &d) { const auto c = d.b.clip(); const std::unique_ptr<QMimeData> m(c ? c->slides.mimeData(c->words) : nullptr); return m ? std::pair{SlideClip::read(m.get()), m->text()} : std::pair{std::optional<SlideClip>(), QString()}; }
private slots:
    void neighboursMakeOnePlace()
    {
        const auto first = spot(1, 1, 1, u"GEN"_s);
        QList<BiblePlace> l; auto t = [&](const BiblePlace &x) { l = places::toggled(x, l); return l; };
        QCOMPARE(t(spot(16, 16)), QList<BiblePlace>({spot(16, 16)})); QCOMPARE(t(first), QList<BiblePlace>({spot(16, 16), first})); QCOMPARE(t(spot(18, 18)).size(), 3);
        QCOMPARE(t(spot(17, 17)), QList<BiblePlace>({spot(16, 18), first})); QVERIFY(places::has(spot(16, 17), l)); QVERIFY(!places::has(spot(16, 19), l)); QVERIFY(!places::has(spot(16, 16, 4), l));
        // Out of the middle, off an end, and a longer piece over what is there.
        QCOMPARE(t(spot(17, 17)), QList<BiblePlace>({spot(16, 16), spot(18, 18), first})); QCOMPARE(t(spot(14, 20)), QList<BiblePlace>({spot(14, 20), first})); QCOMPARE(t(spot(14, 15)), QList<BiblePlace>({spot(16, 20), first})); QCOMPARE(t(spot(16, 20)), QList<BiblePlace>({first})); QVERIFY(t(first).isEmpty());
    }
    void gatheredByTheKeyboard()
    {
        Desk d; const auto a = u"Հովհաննես 3:16"_s;
        d.b.changeOptions([](ScriptureOptions &o) { o.reference = ScriptureOptions::Reference::After; }); d.b.gather(true); QVERIFY(d.b.picks() && d.b.picks()->isEmpty()); QVERIFY(d.b.fields->entry() == Entry::Book);
        d.keys(u"ин 3 16↩"_s); QCOMPARE(d.gathered(), QStringList({a})); QVERIFY(d.b.fields->entry() == Entry::Book); QVERIFY2(!d.live.slide(), "nothing goes to the screen");
        d.keys(u"ис 53 5↩ин⇥3⇥17↩"_s); QCOMPARE(d.gathered(), QStringList({a + u"–17"_s, u"Եսայի 53:5"_s})); QVERIFY(d.b.fields->entry() == Entry::Verse); d.keys(u"↓↩"_s); QCOMPARE(d.gathered().first(), a + u"–18"_s);
        d.keys(u"↩"_s); QVERIFY2(d.gathered().first() == a + u"–17"_s, "once more takes it out"); d.keys(u"99↩"_s); QCOMPARE(d.gathered().size(), 2);
        // Ctrl+C by its place on the keyboard; the field with its whole text chosen does not get in the way.
        d.keys(u"⎋"_s); QVERIFY(d.b.fields->copiesVerses());
        const auto [clip, words] = taken(d); QVERIFY(clip); const auto cues = clip->cues(); QCOMPARE(clip->count(), 3); QStringList labels; for (const auto &c : cues) { QVERIFY(c.isScripture()); labels.append(c.label()->text); }
        QCOMPARE(labels, QStringList({a, u"Հովհաննես 3:17"_s, u"Եսայի 53:5"_s}));
        QCOMPARE(words, u"Հովհաննես line 3 16 by the river Հովհաննես line 3 17 by the river\nՀովհաննես 3:16–17\n\nԵսայի line 53 5 by the river\nԵսայի 53:5"_s);
        // As before afterwards; Escape in the first field ends gathering too.
        d.b.gather(false); d.keys(u"⎋ин 3 16↩"_s); QVERIFY(d.onScreen().startsWith(u"Հովհաննես line 3 16"_s)); const auto on = d.onScreen(); d.b.gather(true); d.keys(u"↓↩"_s); QCOMPARE(d.onScreen(), on); QCOMPARE(d.gathered(), QStringList({u"Հովհաննես 3:17"_s})); d.keys(u"⎋⎋"_s); QVERIFY(!d.b.picks());
    }
    void holdingCtrlNeedsNoButton()
    {
        Desk d; const int ctrl = Qt::ControlModifier, shift = Qt::ShiftModifier;
        d.b.fields->type(u"ин 3 1"_s, Entry::Book); d.b.clickVerse(5); QVERIFY(!d.b.picks()); QVERIFY2(d.chosen() == u"Հովհաննես 3:5"_s, "a plain click only chooses");
        d.b.clickVerse(16, ctrl); QVERIFY2(d.gathered() == QStringList({u"Հովհաննես 3:5"_s, u"Հովհաննես 3:16"_s}), "the verse chosen before comes along"); d.b.clickVerse(20, ctrl); d.b.clickVerse(22, ctrl | shift);
        QCOMPARE(d.gathered(), QStringList({u"Հովհաննես 3:5"_s, u"Հովհաննես 3:16"_s, u"Հովհաննես 3:20–22"_s}));
        d.b.fields->type(u"ис 53 1"_s, Entry::Book); d.b.clickVerse(5, ctrl); QCOMPARE(d.gathered().size(), 4); d.b.clickVerse(7); QVERIFY2(d.gathered().last() == u"Եսայի 53:7"_s, "from now on a click is enough");
        QCOMPARE(taken(d).first->count(), 7); d.b.gather(false);
        // The same verse once more takes it out, and with the last one everything is as before.
        d.b.clickVerse(5, ctrl); d.b.clickVerse(5, ctrl); QVERIFY(!d.b.picks()); QVERIFY(!d.live.slide());
        d.b.fields->type(u"river"_s, Entry::Words); QTRY_VERIFY(d.b.words->hits().size() > 3); d.b.clickHit(2, ctrl); QCOMPARE(d.gathered().size(), 1); d.b.gather(false);
        // A place nobody chose, such as the first verse of a chapter that was opened, is not taken along.
        d.b.chooseChapter(4); d.b.clickVerse(8, ctrl); QCOMPARE(d.gathered().size(), 1);
    }
    void oneVerseWithoutGathering()
    {
        Desk d;
        d.keys(u"ин 3 16-18"_s); QVERIFY(d.b.fields->copiesVerses()); const auto [clip, words] = taken(d); QVERIFY2(clip && clip->count() == 1, "together on one slide, as on the screen"); QVERIFY(words.endsWith(u"Հովհաննես 3:16–18"_s));
        // Letters chosen in a field are letters; a place that is not there gives nothing.
        QMetaObject::invokeMethod(d.w.activeFocusItem(), "select", Q_ARG(int, 0), Q_ARG(int, 1)); QVERIFY(!d.b.fields->copiesVerses()); d.keys(u"⎋ин 99"_s); QVERIFY(!d.b.fields->copiesVerses());
        d.b.fields->type(u"ин 3 1"_s, Entry::Book); d.b.gather(true); for (int n = 1; n <= 5; ++n) { d.b.chooseVerse(n); d.b.pick(); } d.b.changeOptions([](ScriptureOptions &o) { o.versesPerSlide = 2; }); QCOMPARE(taken(d).first->count(), 3);
    }
    /// In a song the slide looks on the screen as it does from the Bible page, and the song as it always did.
    void inASongOnTheScreen()
    {
        Desk d(gardenText(), false); Screen on(dress(d));
        auto *song = d.c.documents()->create(u"Song"_s, d.ws.libraries().first()); QVERIFY(song);
        song->edit(u"Words"_s, [](ProPresentation &p) { const DeckBuilder b; p = b.presentation(u"Song"_s, {{u"Verse 1"_s, {b.cue(QList<ProElement>{songStyle(oneSeen()).elements()[0]}, {})}}}); });
        const auto own = song->content().cues.first(); d.c.commands()->show(own.id(), song); const auto before = on.image(); QVERIFY(!d.live.slide()->fits);
        for (const bool isOwn : {false, true}) {
            d.b.look->use(isOwn); if (isOwn) { d.b.look->arrange(2); d.b.look->set(u"color"_s, QColor(Qt::red)); }
            d.b.fields->type(u"ин 3 16"_s, Entry::Book); d.b.show(); const auto there = on.image(); const auto clip = taken(d).first; QVERIFY(clip);
            auto fresh = clip->cues().first(); fresh.setId(newProID()); song->edit(u"Paste"_s, [&](ProPresentation &p) { p.cues.append(fresh); auto l = p.groups[0].cueIDs(); l.append(fresh.id()); p.groups[0].setCueIDs(l); });
            d.c.commands()->show(own.id(), song); QVERIFY(d.live.slide()->nextFits); QCOMPARE(on.image(), before);
            d.c.commands()->run(Command{Command::Kind::NextSlide}); QCOMPARE(d.live.slide()->cueID, fresh.id()); QVERIFY(d.live.slide()->fits); QCOMPARE(on.image(), there); QVERIFY(there != before);
            // The file itself has the look of the Bible in it.
            if (isOwn) { const auto e = fresh.slide()->elements(); QCOMPARE(e.size(), 2); QCOMPARE(RichText::styled(e[0]).styleAt(0).character.color, ProColor(QColor(Qt::red))); }
            song->edit(u"Remove"_s, [&](ProPresentation &p) { p.cues.removeIf([&](const ProCue &c) { return c.id() == fresh.id(); }); auto l = p.groups[0].cueIDs(); l.removeAll(fresh.id()); p.groups[0].setCueIDs(l); });
        }
    }
    /// Letters that must not get smaller: every part of a long verse comes along.
    void longVersesInParts()
    {
        QStringList l; for (int i = 1; i <= 70; ++i) l.append(u"word%1"_s.arg(i)); const auto text = l.join(u' ');
        Bible b; b.name = u"Long"_s; b.language = u"hy"_s; b.books = {{u"JHN"_s, u"Հովհաննես"_s, {{{1, text}, {2, u"Short"_s}}}}}; Desk d(b, false);
        d.b.changeOptions([](ScriptureOptions &o) { o.longest = 0; }); d.b.look->use(true); d.b.look->arrange(2); d.b.look->setFit({{u"smallest"_s, 70.0}}); d.b.fields->type(u"ин 1 1"_s, Entry::Book); d.b.gather(true); d.b.pick();
        const auto [clip, words] = taken(d); QVERIFY(clip && clip->count() > 1); QStringList said; for (const auto &c : clip->cues()) said.append(plain::text(c.slide()->elements().first()));
        QCOMPARE(said.join(u' '), text); QCOMPARE(words, text + u"\nՀովհաննես 1:1"_s);
    }
    void thePageWhileGathering()
    {
        Desk d;
        d.b.gather(true);
        for (const auto &t : {u"ин 3 16-17"_s, u"ис 53 5"_s, u"1 кор 13 4-7"_s, u"быт 1 1"_s, u"ин 3 20"_s}) { d.b.fields->type(t, Entry::Book); d.b.pick(); } d.settle(); QCOMPARE(d.gathered().size(), 5);
        d.b.unpick(1); QCOMPARE(d.gathered().size(), 4); while (d.b.picks()) d.b.unpick(0); QVERIFY2(!d.b.isGathering(), "without a place there is nothing to gather"); d.b.gather(true);
        d.b.fields->type(u"river"_s, Entry::Words); QTRY_VERIFY(!d.b.words->hits().isEmpty()); d.b.fields->focus(Entry::Words); d.keys(u"↩↓↩"_s); QCOMPARE(d.b.picks()->size(), 1); QCOMPARE(d.b.picks()->first(), spot(1, 2, 1, u"GEN"_s)); d.settle(); QCOMPARE(d.warnings, QStringList());
    }
};
AMVON_TEST(BiblePickTests)

/// Real clicks on the page.
class BibleClickTests : public QObject {
    Q_OBJECT
    using Entry = BibleFields::Entry;
    struct Far : Desk {
        ulong time = 1000;
        Far(const QString &place) : Desk(longText())
        {
            b.fields->type(place, Entry::Book); settle(); w.grabWindow(); settle();
            for (auto *i : all(w.contentItem())) if (i->inherits("QQuickListView") && (!list || i->width() > list->width())) list = i;
        }
        QQuickItem *list = nullptr;
        static QList<QQuickItem *> all(QQuickItem *i) { QList<QQuickItem *> l; if (!i->isVisible()) return l; l.append(i); for (auto *c : i->childItems()) l += all(c); return l; }
        /// Verses of many lengths, so that a narrower line would break elsewhere.
        static Bible longText()
        {
            Bible b; b.name = u"Long"_s; b.abbreviation = u"L"_s; b.language = u"hy"_s; Bible::Book book{u"JHN"_s, u"Հովհաննես"_s, {}};
            for (int k = 0; k < 3; ++k) { Bible::Chapter c; for (int n = 1; n <= 60; ++n) { QStringList l; for (int i = 0; i < n * 7 % 31 + 5; ++i) l.append(u"word%1"_s.arg(i)); c.append({n, l.join(u' ')}); } book.chapters.append(c); }
            b.books = {book}; return b;
        }
        void click(double x, double y)
        {
            time += 2000;
            for (const auto t : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) { QMouseEvent e(t, QPointF(x, y), QPointF(x, y), QPointF(x, y), Qt::LeftButton, t == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, {}, QPointingDevice::primaryPointingDevice()); e.setTimestamp(time += 40); QCoreApplication::sendEvent(&w, &e); }
            settle(); w.grabWindow(); settle();
        }
        /// Where a verse stands in the window; the list itself guesses anew how much is above it. Nothing: out of sight.
        double at(int verse) const { for (auto *i : all(list)) if (i->property("number").toInt() == verse && i->property("words").isValid()) return i->mapToScene({}).y(); return -1; }
    };
private slots:
    void theListStandsStill()
    {
        Far p(u"ин 2 30"_s); auto &b = p.b; QVERIFY(p.list);
        const double top = p.at(30); const QList<double> points{470, 190, 700, 300}; QList<int> under; QVERIFY2(top > 200 && top < 600, qPrintable(QString::number(top)));
        for (const double y : points) { p.click(560, y); under.append(b.spot().from); QCOMPARE(p.at(30), top); } QCOMPARE(QSet<int>(under.begin(), under.end()).size(), 4);
        // The same verses are under the same points as in the beginning.
        auto same = [&](int n) { for (int i = 0; i < n; ++i) { p.click(560, points[i]); if (b.spot().from != under[i] || p.at(30) != top) { qWarning("%d: verse %d for %d, %g for %g", i, b.spot().from, under[i], p.at(30), top); return false; } } return true; };
        // Marks, the slides of a long verse and the way out leave every line where it is.
        b.changeOptions([](ScriptureOptions &o) { o.longest = 40; }); b.renew(); b.show(); p.settle(); QVERIFY(b.air() && b.air()->parts > 1); QCOMPARE(p.at(30), top); QVERIFY(same(4));
        b.gather(true); p.settle(); QVERIFY(same(4)); QCOMPARE(b.picks()->size(), 4); b.gather(false); p.settle(); QVERIFY(same(2));
        // By the keyboard as well, as long as the verse is in sight; one far away comes with its surroundings.
        const int here = under[0]; b.fields->type(QString::number(here - 1), Entry::Verse); p.settle(); QCOMPARE(p.at(30), top); QCOMPARE(b.spot().from, here - 1);
        auto still = [&](int verse) { double was = -2; for (int i = 0; i < 40; ++i) { QTest::qWait(40); const double y = p.at(verse); if (y == was) break; was = y; } return was; };
        b.fields->type(u"58"_s, Entry::Verse); const double low = still(58); QVERIFY(low > 100 && low < 760); QVERIFY2(p.at(30) < 100, "far away from where it was"); b.go(-1); QCOMPARE(still(58), low); for (int i = 0; i < 14; ++i) b.go(-1); QVERIFY(still(43) > 100); QVERIFY(p.at(58) != low);
        b.fields->type(u"2"_s, Entry::Verse); QVERIFY(still(2) > 100); QVERIFY(p.at(1) > p.list->mapToScene({}).y());
    }
    void waysOutOfGathering()
    {
        Far p(u"ин 2 1"_s); auto &b = p.b;
        for (const auto &[x, y, place] : QList<std::tuple<double, double, const char *>>{{100, 500, "under the books"}, {266, 500, "under the chapters"}, {800, 44, "beside the fields"}, {1050, 690, "under the history"}}) {
            b.gather(true); p.settle(); p.click(560, 200); QVERIFY2(b.picks() && b.picks()->size() == 1, place); p.click(x, y); QVERIFY2(!b.picks(), place);
            const auto was = b.spot(); p.click(560, 300); QVERIFY2(!b.picks() && b.spot() != was, "a verse is chosen as ever");
        }
        // The same verse once more.
        b.gather(true); p.settle(); p.click(560, 200); p.click(560, 200); QVERIFY(!b.picks());
        // Escape from any field, once.
        for (const auto e : {Entry::Book, Entry::Chapter, Entry::Verse}) { b.gather(true); b.pick(); b.fields->focus(e); QVERIFY(b.fields->press(Qt::Key_Escape, 0, int(e))); QVERIFY(!b.picks()); }
        b.gather(true); b.pick(); b.fields->type(u"99"_s, Entry::Verse); QVERIFY(b.fields->press(Qt::Key_Escape, 0, int(Entry::Verse))); QVERIFY2(b.picks() && b.picks()->size() == 1, "first it forgets what was typed wrong"); QVERIFY(b.fields->press(Qt::Key_Escape, 0, int(Entry::Book))); QVERIFY(!b.picks());
    }
};
AMVON_TEST(BibleClickTests)
#include "BiblePickTests.moc"
