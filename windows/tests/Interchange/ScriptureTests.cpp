#include "Core/Workspace.h"
#include "Interchange/Bible/BibleShelf.h"
#include "Interchange/Bible/ReferenceParser.h"
#include "Interchange/Bible/Scripture.h"
#include "Support.h"

using namespace Qt::StringLiterals;
using namespace amvon;
using namespace amvon::tests;

class ScriptureTests : public QObject {
    Q_OBJECT
    const Bible b = FakeBible::john();
    static Passage passage(const QString &s) { return references::parse(s).passages.value(0); }
    static QStringList titles(const QList<ScriptureSlide> &l) { QStringList o; for (const auto &s : l) o.append(s.title); return o; }
private slots:
    void versesBecomeSlides()
    {
        ScriptureOptions o;
        const Passage p = passage(u"John 3:1-3,5"_s);
        const auto one = scripture::slides(p, b, nullptr, o);
        QCOMPARE(titles(one), QStringList({u"John 3:1"_s, u"John 3:2"_s, u"John 3:3"_s, u"John 3:5"_s}));
        QCOMPARE(one[0].texts, QStringList{u"Verse number 1 speaks of the river."_s});
        o.versesPerSlide = 2;
        o.numbers = true;
        const auto two = scripture::slides(p, b, nullptr, o);
        QCOMPARE(titles(two), QStringList({u"John 3:1–2"_s, u"John 3:3"_s, u"John 3:5"_s}));
        QCOMPARE(two[0].texts, QStringList{u"1 Verse number 1 speaks of the river. 2 Verse number 2 speaks of the river."_s});
        o.newLines = true;
        o.numbers = false;
        o.addsTranslation = true;
        const auto three = scripture::slides(p, b, nullptr, o)[0];
        QVERIFY(three.texts[0].contains(u'\n'));
        QCOMPARE(three.references, QStringList{u"John 3:1–2 (GT)"_s});
    }
    void longVersesAreDivided()
    {
        const QString t = u"The first sentence is here. The second one, a little longer than the first, follows it; and the third closes the verse with a few more words."_s;
        for (int n = 2; n <= 4; ++n) {
            const auto d = scripture::divide(t, n);
            QCOMPARE(d.size(), n);
            QCOMPARE(d.join(u' '), t);
            for (const auto &x : d) QVERIFY(x.size() < t.size() * 3 / 2 / n + 20);
        }
        QVERIFY(QString(u";.,"_s).contains(scripture::divide(t, 2)[0].back()));
        QCOMPARE(scripture::divide(u"word"_s, 3), QStringList{u"word"_s});
        ScriptureOptions o;
        o.longest = 40;
        QCOMPARE(titles(scripture::slides(passage(u"Gen 1:1-2"_s), b, nullptr, o)), QStringList({u"Genesis 1:1"_s, u"Genesis 1:2"_s, u"Genesis 1:2"_s}));
        // Letters that must not get smaller: no more words on a slide than fit, and none is lost.
        const auto fits = scripture::slides(passage(u"Gen 1:1-2"_s), b, nullptr, ScriptureOptions(), [](const QStringList &x) { return double(x[0].size()) / 24; });
        QStringList all;
        for (const auto &s : fits) { QVERIFY(s.texts[0].size() <= 24); all.append(s.texts[0]); }
        QCOMPARE(all.join(u' '), u"The garden was quiet. A river ran through it, and trees grew on both sides of the water."_s);
    }
    void twoTranslationsSideBySide()
    {
        const Bible ru{u"Текст"_s, {}, u"ru"_s, {{u"JHN"_s, u"Иоанна"_s, {{}, {}, {{1, u"Первый"_s}, {2, u"Второй и третий"_s, 3}}}}}};
        ScriptureOptions o;
        o.secondBox = u"Русский"_s;
        o.sideBySide = true;
        const auto s = scripture::slides(passage(u"John 3:1-4"_s), b, &ru, o);
        QStringList second;
        for (const auto &x : s) second.append(x.texts[1]);
        QCOMPARE(second, QStringList({u"Первый"_s, u"Второй и третий"_s, u"Второй и третий"_s, {}}));
        QCOMPARE(s[1].references, QStringList({u"John 3:2"_s, u"Иоанна 3:2–3"_s}));
        const auto p = ProPresentation::parse(scripture::presentation(u"John 3"_s, {{u"John 3:1–4"_s, s}}, o, DeckBuilder()).encoded());
        QVERIFY(p);
        QCOMPARE(p->groups.size(), 1);
        QCOMPARE(p->groups[0].name(), u"John 3:1–4"_s);
        QCOMPARE(p->cues.size(), 4);
        const auto e = p->cues[0].slide()->elements();
        QCOMPARE(e[1].name(), u"Русский"_s);
        QCOMPARE(plain::text(e[0]), u"Verse number 1 speaks of the river.\nJohn 3:1"_s);
        QCOMPARE(plain::text(e[1]), u"Первый\nИоанна 3:1"_s);
        QVERIFY(e[0].frame().x + e[0].frame().width < e[1].frame().x);
        o.versesPerSlide = 3;
        QCOMPARE(scripture::slides(passage(u"John 3:1-3"_s), b, &ru, o)[0].texts[1], u"Первый Второй и третий"_s);
        // The psalm numbers of the second translation differ.
        const Bible h = FakeBible::psalms({{9, 20}, {10, 18}, {23, 6}}), g = FakeBible::psalms({{9, 39}, {22, 6}}, u"ru"_s);
        QCOMPARE(scripture::slides(passage(u"Psalm 23:1"_s), h, &g, ScriptureOptions())[0].texts, QStringList({u"p23v1"_s, u"p22v1"_s}));
        QCOMPARE(scripture::slides(passage(u"Псалом 22:1"_s), g, &h, ScriptureOptions())[0].references, QStringList({u"Псалом 22:1"_s, u"Psalm 23:1"_s}));
    }
    void referencePlaces()
    {
        const auto s = scripture::slides(passage(u"John 3:16"_s), b, nullptr, ScriptureOptions())[0];
        auto made = [&](ScriptureOptions::Reference r) { ScriptureOptions o; o.reference = r; QStringList l; for (const auto &e : scripture::cue(s, o, DeckBuilder()).slide()->elements()) l.append(plain::text(e)); return l; };
        const QString t = u"Verse number 16 speaks of the river."_s;
        using R = ScriptureOptions::Reference;
        QCOMPARE(made(R::After), QStringList{t + u"\nJohn 3:16"_s});
        QCOMPARE(made(R::Before), QStringList{u"John 3:16\n"_s + t});
        QCOMPARE(made(R::None), QStringList{t});
        QCOMPARE(made(R::Box), QStringList({t, u"John 3:16"_s}));
    }
    void aWholeChapter()
    {
        const auto one = scripture::chapter(3, u"JHN"_s, 16, 16, b, nullptr, ScriptureOptions());
        QCOMPARE(one.slides.size(), 20);
        QCOMPARE(one.places[15], (ChapterSlides::Place{16, 16, 1, 1}));
        const auto three = scripture::chapter(3, u"JHN"_s, 16, 18, b, nullptr, ScriptureOptions());
        QCOMPARE(three.slides.size(), 18);
        QCOMPARE(three.places[15], (ChapterSlides::Place{16, 18, 1, 1}));
        QVERIFY(scripture::chapter(9, u"JHN"_s, 1, 1, b, nullptr, ScriptureOptions()).slides.isEmpty());
    }
    void theFileSaysItIsScripture()
    {
        const Passage p = passage(u"John 3:16-18"_s);
        const auto made = scripture::presentation(u"x"_s, {{u"x"_s, scripture::slides(p, b, nullptr, ScriptureOptions())}}, ScriptureOptions(), DeckBuilder(), &p, &b);
        QVERIFY(made.isScripture());
        const auto m = made.raw.message(15);
        QVERIFY(m);
        QCOMPARE(m->string(2), std::optional(u"John"_s));
        QCOMPARE(m->message(3)->integer(1), 3);
        QCOMPARE(m->message(4)->integer(1), 16);
        QCOMPARE(m->message(4)->integer(2), 18);
        QCOMPARE(m->string(5), std::optional(u"Garden Text"_s));
        QCOMPARE(m->string(6), std::optional(u"GT"_s));
    }
    void optionsAsTheMacWritesThem()
    {
        ScriptureOptions o;
        const auto j = json::write(o).toObject();
        QCOMPARE(QJsonDocument(j).toJson(QJsonDocument::Compact), QByteArray(R"({"addsTranslation":false,"firstBox":"Original","longest":260,"newLines":false,"numbers":false,"reference":"after","secondBox":"Armenian","sideBySide":false,"versesPerSlide":1})"));
        ScriptureOptions back;
        QVERIFY(json::read(QJsonValue(j), back));
        QCOMPARE(back, o);
    }
};
AMVON_TEST(ScriptureTests)

class ShelfTests : public QObject {
    Q_OBJECT
private slots:
    void translationsAreKept()
    {
        const Scratch s;
        const QString root = s(u"Workspace"_s), file = s.write(u"jhn.usfm"_s, u"\\id JHN - Garden Text\n\\h John\n\\c 3\n\\v 16 The river ran.");
        Workspace ws(root); BibleShelf shelf(ws);
        const auto a = shelf.add(file);
        QVERIFY(a.isNew);
        QCOMPARE(a.info.name, u"Garden Text"_s);
        QCOMPARE(a.info.verses, 1);
        QVERIFY(!shelf.add(file).isNew);
        QCOMPARE(shelf.list.items().size(), 1);
        shelf.list.flush();
        BibleShelf again(ws);
        QCOMPARE(again.load(a.info.id)->bible.books[0].chapter(3)[0].text, u"The river ran."_s);
        QVERIFY(failure([&] { shelf.add(s.write(u"bad.txt"_s, u"nothing")); }));
        // A removed text goes to the Recycle Bin, not away.
        QStringList gone;
        again.discard = [&](const QString &p) { gone.append(QFileInfo(p).fileName()); QFile::remove(p); };
        again.remove(a.info.id);
        QVERIFY(again.list.items().isEmpty());
        QCOMPARE(gone, QStringList{text(a.info.id) + u".json"_s});
        QVERIFY(s.files(u"Workspace/Bibles"_s).isEmpty());
    }
    /// The same bytes as the Mac app, so the same text is known as the same.
    void packedAsOnTheMac()
    {
        const Bible b{u"Garden / \"Text\""_s, u"GT"_s, u"hy"_s, {{u"GEN"_s, u"Ծննդոց"_s, {{{1, u"Այգին\\ խաղաղ/էր։ \u2028x\u007f\t\u0001"_s}, {2, u"Два 😀 и три"_s, 3}}, {}}}}};
        const auto p = BibleShelf::pack(b);
        QCOMPARE(p.data.size(), 230);
        QCOMPARE(p.fingerprint, u"5c79378d9f117a9f3e791ccd562e8b415ac8ff34da365b510c871299dd04ec6f"_s);
    }
    void passagesGoOnAirAndOldOnesGo()
    {
        const Scratch s;
        Workspace ws(s(u"Workspace"_s));
        AppContext c(&ws);
        const auto slides = scripture::slides(references::parse(u"John 3:1-3"_s).passages[0], FakeBible::john(), nullptr, ScriptureOptions());
        const auto p = scripture::presentation(u"John 3:1–3"_s, {{u"John 3:1–3"_s, slides}}, ScriptureOptions(), DeckBuilder());
        auto *d = passages::open(p, c);
        QVERIFY(d);
        QVERIFY(c.commands()->show(d->content().cues[0].id(), d));
        QCOMPARE(c.live()->slide()->total, 3);
        QVERIFY(c.commands()->run(Command::nextSlide()));
        QCOMPARE(c.live()->slide()->index, 1);
        QCOMPARE(QFileInfo(d->path()).fileName(), u"John 3-1–3.pro"_s);
        const QString path = d->path();
        for (int i = 0; i < passages::keep + 5; ++i) QVERIFY(passages::open(p, c));
        QVERIFY(QDir(QFileInfo(path).absolutePath()).entryList(QDir::Files).size() <= passages::keep + 1);
        QVERIFY(QFileInfo::exists(path)); // still on air
        QCOMPARE(ws.libraries().size(), 1);
    }
};
AMVON_TEST(ShelfTests)
#include "ScriptureTests.moc"
