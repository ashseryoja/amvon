#include "Desk.h"
#include "Render/RichText.h"
#include "Render/SlideRenderer.h"

using namespace amvon;
using namespace amvon::tests;
using namespace Qt::StringLiterals;

/// The page driven by keys alone, as during a service.
class BiblePageTests : public QObject {
    Q_OBJECT
    using Entry = BibleFields::Entry;
private slots:
    void bookChapterVerseReturn()
    {
        Desk d;
        QCOMPARE(d.warnings, QStringList());
        QVERIFY(d.b.fields->entry() == Entry::Book);
        // Russian names for an Armenian text, all in one breath.
        d.keys(u"ин"_s); QCOMPARE(d.text(Entry::Book), u"ин"_s); QCOMPARE(d.text(Entry::Chapter), u"1"_s); QCOMPARE(d.text(Entry::Verse), u"1"_s);
        d.keys(u" 3 16"_s); QCOMPARE(d.text(Entry::Chapter), u"3"_s); QCOMPARE(d.text(Entry::Verse), u"16"_s);
        d.keys(u"⎋ин⇥3"_s); QCOMPARE(d.text(Entry::Book), u"Հովհաննես"_s); QCOMPARE(d.text(Entry::Chapter), u"3"_s); QCOMPARE(d.text(Entry::Verse), u"1"_s);
        d.keys(u"⇥16"_s); QVERIFY(d.b.fields->entry() == Entry::Verse); QCOMPARE(d.chosen(), u"Հովհաննես 3:16"_s); QVERIFY(!d.live.slide());
        d.keys(u"↩"_s); QCOMPARE(d.onScreen(), u"Հովհաննես line 3 16 by the river\nՀովհաննես 3:16"_s); QCOMPARE(d.onAir(), d.chosen()); QCOMPARE(d.field(), u"16"_s);
        // Another verse of the chapter is a number and Return. The next book is typed straight away.
        d.keys(u"2↩"_s); QVERIFY(d.onScreen().startsWith(u"Հովհաննես line 3 2 by"_s));
        d.keys(u"мар⇥4⇥1↩"_s); QVERIFY2(d.onScreen().startsWith(u"Մարկոս line 4 1 by"_s), qPrintable(d.onScreen())); d.settle();
        QCOMPARE(d.text(Entry::Book), u"Մարկոս"_s); QCOMPARE(d.text(Entry::Chapter), u"4"_s); QCOMPARE(d.text(Entry::Verse), u"1"_s); QVERIFY(!d.b.fields->matches());
        QCOMPARE(d.m.options().recentPassages, QStringList({u"Մարկոս 4:1"_s, u"Հովհաննես 3:2"_s, u"Հովհաննես 3:16"_s}));
        // Tab goes round, Shift+Tab back.
        d.keys(u"⇥"_s); QVERIFY(d.b.fields->entry() == Entry::Book); QCOMPARE(d.field(), u"Մարկոս"_s); d.keys(u"⇤"_s); QVERIFY(d.b.fields->entry() == Entry::Verse); d.keys(u"⇤"_s); QVERIFY(d.b.fields->entry() == Entry::Chapter); QCOMPARE(d.field(), u"4"_s);
        // Return leads on as well as Tab does, and only a verse goes to the screen.
        d.keys(u"⎋john↩5↩"_s); QVERIFY(d.b.fields->entry() == Entry::Verse); QVERIFY(d.onScreen().startsWith(u"Մարկոս line 4 1 by"_s)); d.keys(u"7↩"_s); QVERIFY(d.onScreen().startsWith(u"Հովհաննես line 5 7 by"_s));
    }
    void inOneLine()
    {
        Desk d;
        for (const auto &[t, want] : QList<std::pair<QString, QString>>{{u"ин 3 16↩"_s, u"Հովհաննես 3:16"_s}, {u"1 кор 13:4-7↩"_s, u"1 Կորնթացիներին 13:4–7"_s}, {u"1кор 2 9↩"_s, u"1 Կորնթացիներին 2:9"_s}, {u"Հուդա 5↩"_s, u"Հուդա 1:5"_s}, {u"isa 53 5↩"_s, u"Եսայի 53:5"_s}}) { d.keys(u"⎋"_s + t); QCOMPARE(d.onAir(), want); }
        d.keys(u"⎋ин 4↩"_s); QVERIFY(d.b.fields->entry() == Entry::Verse); QCOMPARE(d.chosen(), u"Հովհաննես 4:1"_s); QCOMPARE(d.onAir(), u"Եսայի 53:5"_s);
        // “3:16” typed into the chapter.
        d.keys(u"⎋ин⇥3:16↩"_s); QCOMPARE(d.onAir(), u"Հովհաննես 3:16"_s);
    }
    void booksWhileTyping()
    {
        Desk d;
        d.keys(u"и"_s); QCOMPARE(d.matches(), QStringList({u"JOB"_s, u"ISA"_s, u"JOL"_s, u"JHN"_s, u"1JN"_s, u"JUD"_s})); QCOMPARE(d.b.spot().book, u"JOB"_s); QCOMPARE(d.b.fields->matches()->first().said, u"Иов"_s);
        d.keys(u"↓↓"_s); QCOMPARE(d.b.spot().book, u"JOL"_s); QCOMPARE(d.matches().size(), 6); QCOMPARE(d.field(), u"и"_s); d.keys(u"⇥2⇥3↩"_s); QVERIFY(d.onScreen().startsWith(u"Հովել line 2 3 by"_s));
        const auto &f = d.b.first()->finder;
        for (const auto &[t, c] : QList<std::pair<QString, QString>>{{u"ин"_s, u"JHN"_s}, {u"кор"_s, u"1CO"_s}, {u"2 к"_s, u"2CO"_s}, {u"2к"_s, u"2CO"_s}, {u"1 ин"_s, u"1JN"_s}, {u"հովհ"_s, u"JHN"_s}, {u"հովե"_s, u"JOL"_s}, {u"rev"_s, {}}, {u"коринф"_s, u"1CO"_s}, {u"by"_s, u"JHN"_s}, {u"bjfy"_s, u"JHN"_s}, {u"ощрт"_s, u"JHN"_s}, {u"Иоанна"_s, u"JHN"_s}, {u"Первое послание к Коринфянам"_s, u"1CO"_s}}) {
            const auto l = f.find(t); QCOMPARE(l.isEmpty() ? QString() : l.first().code, c);
        }
        QCOMPARE(f.find(u"ин"_s).size(), 2); QCOMPARE(f.find(u"ин"_s)[1].code, u"1JN"_s); QCOMPARE(f.find(u"ин"_s).first().said, u"Иоанна"_s); QVERIFY(f.find(u"հովհ"_s).first().said.isEmpty());
    }
    void numbersThatAreNotThere()
    {
        Desk d;
        d.keys(u"ин⇥3⇥16↩"_s); const auto on = d.onScreen();
        d.keys(u"41"_s); QCOMPARE(d.b.fields->trouble()->text, u"Հովհաննես 3 has 40 verses"_s); d.keys(u"↩"_s); QCOMPARE(d.onScreen(), on);
        d.keys(u"⇤99"_s); QCOMPARE(d.b.fields->trouble()->text, u"Հովհաննես has 21 chapters"_s); d.keys(u"⇥"_s); QVERIFY(d.b.fields->entry() == Entry::Chapter); d.keys(u"↩"_s); QVERIFY(d.b.fields->entry() == Entry::Chapter); QVERIFY(d.chosen().startsWith(u"Հովհաննես 9:"_s));
        d.keys(u"2⇥↩"_s); QVERIFY(d.onScreen().startsWith(u"Հովհաննես line 2 1 by"_s));
        // No such book: Return looks for the words in the text instead.
        d.keys(u"⎋river⇥"_s); QVERIFY(d.b.fields->entry() == Entry::Book); QVERIFY(d.b.fields->matches() && d.b.fields->matches()->isEmpty()); QVERIFY(d.b.fields->trouble()); d.keys(u"↩"_s); QVERIFY(d.b.fields->entry() == Entry::Words); QCOMPARE(d.text(Entry::Words), u"river"_s);
        QVERIFY(d.until([&] { return !d.b.words->hits().isEmpty(); }));
        QCOMPARE(d.b.words->total(), d.b.first()->bible.verseCount()); QCOMPARE(d.b.words->hits().size(), 300); d.keys(u"↓↓↩"_s); QVERIFY2(d.onScreen().startsWith(u"Ծննդոց line 1 3 by"_s), qPrintable(d.onScreen())); QVERIFY(d.b.fields->entry() == Entry::Words);
        d.b.setSearchesBook(true); QVERIFY(d.until([&] { return d.b.words->total() == 2000; }));
        d.keys(u"⎋"_s); QVERIFY(!d.b.fields->isSearching()); QVERIFY(d.b.fields->entry() == Entry::Book); QCOMPARE(d.chosen(), u"Ծննդոց 1:3"_s); QVERIFY(d.b.words->hits().isEmpty());
    }
    void theScreenGoesAlong()
    {
        Desk d;
        const QDir folder(d.s(u"Workspace/Passages"_s));
        auto files = [&] { return int(folder.entryList(QDir::Files).size()); };
        auto line = [&](int c, int v) { return d.onScreen().contains(u"line %1 %2 "_s.arg(c).arg(v)); };
        // Before Return the arrows only choose. Afterwards they turn the pages on the screen.
        d.keys(u"ин⇥3⇥38↓"_s); QCOMPARE(d.chosen(), u"Հովհաննես 3:39"_s); QVERIFY(!d.live.slide()); d.keys(u"↑↩↓"_s); QVERIFY(line(3, 39)); QCOMPARE(d.chosen(), u"Հովհաննես 3:39"_s); QCOMPARE(d.field(), u"39"_s);
        d.keys(u"→"_s); QVERIFY(line(3, 40)); QTRY_COMPARE(files(), 1);
        // Over the end of the chapter and back.
        d.keys(u" "_s); QVERIFY(line(4, 1)); QCOMPARE(d.chosen(), u"Հովհաննես 4:1"_s); d.keys(u"←"_s); QVERIFY(line(3, 40)); QTRY_COMPARE(files(), 2); d.keys(u"↓⤓⤓"_s); QVERIFY(line(4, 3)); d.keys(u"⤒"_s); QVERIFY(line(4, 2));
        // A number that is being typed leaves the screen alone, and Page Down still belongs to it.
        d.keys(u"9"_s); QCOMPARE(d.chosen(), u"Հովհաննես 4:9"_s); QVERIFY(line(4, 2)); d.keys(u"↓"_s); QCOMPARE(d.chosen(), u"Հովհաննես 4:10"_s); QVERIFY(line(4, 2)); d.keys(u"⤓"_s); QVERIFY(line(4, 3)); QCOMPARE(d.chosen(), u"Հովհաննես 4:10"_s);
        d.keys(u"↩"_s); QVERIFY(line(4, 10));
        // A remote goes on from here, and the page follows.
        QVERIFY(d.c.commands()->run(Command{Command::Kind::NextSlide})); d.settle(); QCOMPARE(d.chosen(), u"Հովհաննես 4:11"_s); QCOMPARE(d.field(), u"11"_s); QCOMPARE(d.onAir(), d.chosen());
        // Cleared: the arrows choose again.
        d.b.clear(); d.settle(); QVERIFY(!d.b.air()); QVERIFY(!d.live.slide()); d.keys(u"↓"_s); QCOMPARE(d.chosen(), u"Հովհաննես 4:12"_s); QVERIFY(!d.live.slide());
        // The last verse of a book is the end.
        d.keys(u"⎋ин 21 40↩↓"_s); QVERIFY(line(21, 40));
    }
    void severalVerses()
    {
        Desk d;
        d.keys(u"ин⇥3⇥16-18↩"_s); QCOMPARE(d.chosen(), u"Հովհաննես 3:16–18"_s); QCOMPARE(d.field(), u"16–18"_s); const auto t = d.onScreen(); QVERIFY(t.contains(u"line 3 16 "_s) && t.contains(u"line 3 18 "_s) && t.endsWith(u"3:16–18"_s));
        d.keys(u"↓"_s); QVERIFY(d.onScreen().contains(u"line 3 19 "_s)); QCOMPARE(d.chosen(), u"Հովհաննես 3:19"_s); d.keys(u"↑"_s); QVERIFY(d.onScreen().endsWith(u"3:16–18"_s)); QCOMPARE(d.chosen(), u"Հովհաննես 3:16–18"_s);
        // Shift and the arrows take more or fewer. One verse alone is not part of the three any more.
        d.keys(u"5⇓⇓⇑"_s); QCOMPARE(d.chosen(), u"Հովհաննես 3:5–6"_s); d.keys(u"↩"_s); QVERIFY(d.onScreen().endsWith(u"3:5–6"_s)); d.keys(u"17↩"_s); QVERIFY(d.onScreen().endsWith(u"3:17"_s)); QVERIFY(!d.onScreen().contains(u"line 3 16"_s));
        d.b.changeOptions([](ScriptureOptions &o) { o.versesPerSlide = 2; }); d.keys(u"3↩"_s); QVERIFY(d.onScreen().endsWith(u"3:3–4"_s)); d.keys(u"↓"_s); QVERIFY(d.onScreen().endsWith(u"3:5–6"_s));
        // The options are changed while a verse is on: the next one has them.
        d.b.changeOptions([](ScriptureOptions &o) { o.versesPerSlide = 1; o.reference = ScriptureOptions::Reference::None; }); d.keys(u"↓"_s); QVERIFY(d.onScreen().startsWith(u"Հովհաննես line 3 7 by the river"_s)); QVERIFY(!d.onScreen().contains(u'\n'));
        d.b.chooseVerse(9); d.b.chooseVerse(12, true); QCOMPARE(d.chosen(), u"Հովհաննես 3:9–12"_s); d.b.chooseVerse(7, true); QCOMPARE(d.chosen(), u"Հովհաննես 3:7–12"_s);
    }
    void longAndJoinedVerses()
    {
        QStringList long_; for (int i = 1; i <= 40; ++i) long_.append(u"Sentence %1 is here."_s.arg(i));
        Desk d(made(u"en"_s, u"John"_s, {{{1, u"one"_s}, {2, long_.join(u' ')}, {3, u"three to five"_s, 5}, {6, u"six"_s}}, {}, {{1, u"third chapter"_s}}}));
        d.keys(u"john⇥1⇥2↩"_s); QVERIFY(d.b.air()); const int n = d.b.air()->parts; QVERIFY(n > 2); QCOMPARE(d.b.air()->part, 1); d.keys(u"↓"_s); QCOMPARE(d.b.air()->part, 2); QCOMPARE(d.chosen(), u"John 1:2"_s); d.keys(QString(n - 1, u'↓')); QCOMPARE(d.chosen(), u"John 1:3–5"_s); QCOMPARE(d.field(), u"3–5"_s);
        d.keys(u"↑"_s); QCOMPARE(d.b.air()->part, n); QCOMPARE(d.chosen(), u"John 1:2"_s); d.keys(u"4↩"_s); QCOMPARE(d.onAir(), u"John 1:3–5"_s); d.keys(u"↓"_s); QCOMPARE(d.chosen(), u"John 1:6"_s);
        // A chapter this Bible does not have is stepped over.
        d.keys(u"↓"_s); QCOMPARE(d.chosen(), u"John 3:1"_s); QVERIFY(d.onScreen().startsWith(u"third chapter"_s)); d.keys(u"↑"_s); QCOMPARE(d.chosen(), u"John 1:6"_s); d.keys(u"⇤2"_s); QCOMPARE(d.b.fields->trouble()->text, u"John 2 is not in this Bible"_s); d.keys(u"⎋⇥↓"_s); QCOMPARE(d.chosen(), u"John 3:1"_s);
    }
    void typedBeforeTheTextIsThere()
    {
        Scratch s; Workspace ws(s(u"Workspace"_s));
        { BibleShelf shelf(ws); shelf.add(gardenText(), u"x"_s); shelf.list.flush(); }
        AppContext c(&ws); InterchangeModel m(&c); auto &b = *m.bible;
        b.fields->type(u"ин 3 1"_s, Entry::Book); b.fields->type(u"ин 3 16"_s, Entry::Book); QVERIFY(!b.first()); QCOMPARE(b.fields->text(Entry::Book), u"ин 3 16"_s);
        bool there = false; b.start([&] { there = true; }); QTRY_VERIFY(there);
        QCOMPARE(b.title(b.spot()), u"Հովհաննես 3:16"_s); QCOMPARE(b.fields->text(Entry::Book), u"ин 3 16"_s);
        m.settings.flush();
    }
    /// From the keys to the light on the screen, in the style of that screen.
    void peopleSeeTheWholeVerse()
    {
        Desk d(made(u"hy"_s, u"Հովհաննես"_s, {{{1, u"Over the river and under the trees we go "_s.repeated(6)}, {2, u"Short"_s}}}), false);
        Screen on(dress(d));
        auto lit = [&] { return on.rows([](const QColor &c) { return c.valueF() > 0.4; }); };
        QCOMPARE(lit().first, -1); d.b.fields->type(u"ин 1 1"_s, Entry::Book); d.b.show(); QVERIFY(d.live.slide() && d.live.slide()->fits);
        const auto r = lit(); QVERIFY2(r.first > 0 && r.second <= 113 && r.second - r.first > 60, qPrintable(u"inside its place: %1–%2"_s.arg(r.first).arg(r.second)));
        const auto e = theming::fit(songStyle(oneSeen()), d.live.slide()->slide).elements().first(); const TextLayout words(e);
        QVERIFY2(words.height <= words.area.height() && words.height > words.area.height() * 0.8, "all of it, and as big as the place allows");
        // The same words as a song are left the way the style has them.
        auto song = *d.live.slide(); song.fits = false; d.live.setSlide(song); QCOMPARE(lit().first, -1); d.b.clear(); QCOMPARE(lit().first, -1);
    }
    void placesInAStyle()
    {
        auto dressed = [](const QList<std::pair<QString, QString>> &texts, const QList<std::pair<QString, ProRect>> &boxes, bool across = false) {
            const DeckBuilder b; auto x = b.boxes(texts);
            if (across) { x[0].frame = {90, 90, 800, 900}; x[1].frame = {1000, 90, 800, 900}; }
            return theming::fit(songStyle(boxes), *b.cue(x).slide()).elements();
        };
        const QString verse = u"word "_s.repeated(40); const auto place = oneSeen()[1].second;
        const auto one = dressed({{u"Original"_s, verse}}, oneSeen()); QCOMPARE(one.size(), 1); QVERIFY(one[0].frame() == place); QVERIFY(one[0].textScaling() == ProElement::Scaling::FontDown);
        // Two texts and one place: they share it, and the longer one gets more of it.
        const auto two = dressed({{u"Original"_s, verse}, {u"Armenian"_s, verse + verse}}, oneSeen()); QCOMPARE(two.size(), 2); const auto a = two[0].frame(), b = two[1].frame(); QCOMPARE(a.y, 0.0); QVERIFY(a.height < b.height && a.y + a.height < b.y && b.y + b.height <= 450.5);
        const auto beside = dressed({{u"Original"_s, verse}, {u"Armenian"_s, verse}}, oneSeen(), true); QVERIFY(beside[0].frame().x + beside[0].frame().width < beside[1].frame().x); QCOMPARE(beside[1].frame().height, 450.0);
        // Two places: each text has its own, whatever the order.
        const auto own = dressed({{u"Armenian"_s, u"a"_s}, {u"Original"_s, u"b"_s}}, {{u"Original"_s, {0, 0, 1920, 500}}, {u"Armenian"_s, {0, 540, 1920, 500}}}); QCOMPARE(own[0].frame().y, 540.0); QCOMPARE(own[1].frame().y, 0.0);
        // Nothing to be seen in the style at all: it is as with songs.
        QVERIFY(dressed({{u"Original"_s, verse}}, {oneSeen()[0]})[0].frame() == oneSeen()[0].second);
    }
    void theFileSaysItIsScripture()
    {
        Desk d(gardenText(), false);
        d.b.fields->type(u"ин 3 16-18"_s, Entry::Book); d.b.save(); QTRY_VERIFY(!d.b.savedPath().isEmpty()); const auto p = ProPresentation::parse(content(d.b.savedPath())).value(); QVERIFY(p.isScripture());
        const auto m = p.raw.message(15); QVERIFY(m); QCOMPARE(m->string(2), u"Հովհաննես"_s); QCOMPARE(m->message(3)->integer(1), 3); QCOMPARE(m->message(3)->integer(2), 3); QCOMPARE(m->message(4)->integer(1), 16); QCOMPARE(m->message(4)->integer(2), 18); QCOMPARE(m->string(5), u"Garden Text"_s); QCOMPARE(m->string(6), u"GT"_s);
        QVERIFY(!ProPresentation(u"Song"_s).isScripture());
    }
    /// Whatever is chosen for the slides is on the screen at once, and nothing comes back that was cleared.
    void optionsAreOnTheScreenAtOnce()
    {
        Desk d; dress(d); auto set = [&](const char *name, const QVariant &v) { d.b.setOption(QString::fromLatin1(name), v); return d.onScreen(); };
        d.keys(u"ин 3 16↩"_s); QVERIFY(!d.onScreen().contains(u"16 "_s + u"Հ"_s));
        QVERIFY(set("numbers", true).startsWith(u"16"_s)); QVERIFY(set("reference", u"before"_s).contains(u"3:16"_s)); QVERIFY(set("addsTranslation", true).contains(u"GT"_s)); QVERIFY(set("versesPerSlide", 2).contains(u"line 3 17"_s));
        QCOMPARE(d.onAir(), u"Հովհաննես 3:16–17"_s);
        // The style too, which has a menu of its own.
        const auto before = d.live.slide()->slide; d.m.setTheme(u"scripture.theme"_s, u"Songs"_s, d.ws.theme(u"Songs"_s)->slides.first().id()); QVERIFY(d.live.slide()->slide != before);
        d.b.clear(); QVERIFY(!d.live.slide()); QVERIFY(set("numbers", false).isEmpty()); QVERIFY(!d.live.slide());
    }
    /// Keys faster than the search mean what it finds, not what was there before.
    void returnWaitsForTheWords()
    {
        Desk d; d.b.fields->focus(Entry::Words); d.keys(u"line 3 16↓↓↩"_s); QVERIFY(!d.live.slide()); QVERIFY(d.until([&] { return d.live.slide().has_value(); })); QCOMPARE(d.b.words->chosen(), 2); QVERIFY(d.onScreen().startsWith(d.b.words->hit()->text));
        // Other words, or Escape, take the key back.
        d.b.clear(); d.b.fields->focus(Entry::Words); d.keys(u"⎋"_s); d.b.fields->focus(Entry::Words); d.keys(u"line 4 5↩⎋"_s); QTest::qWait(250); QVERIFY(!d.live.slide()); QVERIFY(!d.b.words->isRunning());
        d.b.fields->focus(Entry::Words); d.keys(u"line 4↩ 5"_s); QVERIFY(d.until([&] { return !d.b.words->isRunning(); })); QTest::qWait(50); QVERIFY(!d.live.slide());
    }
    void kept()
    {
        Desk d(gardenText(), false);
        d.b.fields->type(u"ин 3 16"_s, Entry::Book); d.b.show(); d.b.save(); QTRY_VERIFY(!d.b.savedPath().isEmpty()); QCOMPARE(QFileInfo(d.b.savedPath()).fileName(), u"Հովհաննես 3-16.pro"_s); QVERIFY(d.b.problemText().isEmpty());
        QVERIFY(d.b.open(u"Մարկոս 4:1–3"_s)); QCOMPARE(d.chosen(), u"Մարկոս 4:1–3"_s); QVERIFY(!d.b.open(u"Nothing 1"_s)); QVERIFY(d.b.slides.sample(d.b.spot()));
        // The next start opens where the last one ended, and another translation keeps the place.
        d.m.settings.flush(); d.m.shelf.list.flush();
        { Workspace w(d.s(u"Workspace"_s)); AppContext c(&w); InterchangeModel again(&c); bool there = false; again.bible->start([&] { there = true; }); QTRY_VERIFY(there); QCOMPARE(again.bible->title(again.bible->spot()), u"Հովհաննես 3:16"_s); }
        Bible other; other.name = u"Other"_s; other.language = u"hy"_s; Bible::Book mark{u"MRK"_s, u"Marcos"_s, {}};
        for (int k = 1; k <= 5; ++k) { Bible::Chapter c; for (int v = 1; v <= 9; ++v) c.append({v, u"other %1 %2"_s.arg(k).arg(v)}); mark.chapters.append(c); }
        other.books = {mark};
        const auto id = d.m.shelf.add(other, u"y"_s).info.id; bool there = false; d.b.useFirst(id, [&] { there = true; }); QTRY_VERIFY(there);
        QCOMPARE(d.chosen(), u"Marcos 4:1–3"_s); d.b.show(); QCOMPARE(d.onScreen(), u"other 4 1 other 4 2 other 4 3\nMarcos 4:1–3"_s);
        d.b.removeText(id.toString()); QTRY_VERIFY(d.b.first() && d.b.first()->info.name == u"Garden Text"); d.b.removeText(d.b.first()->info.id.toString()); QTRY_VERIFY(!d.b.first());
    }
private:
    static Bible made(const QString &language, const QString &book, const QList<Bible::Chapter> &chapters) { Bible b; b.name = u"T"_s; b.language = language; b.books = {{u"JHN"_s, book, chapters}}; return b; }
};
AMVON_TEST(BiblePageTests)
#include "BiblePageTests.moc"
