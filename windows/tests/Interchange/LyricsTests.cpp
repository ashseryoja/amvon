#include "Interchange/Lyrics.h"
#include "Support.h"

using namespace Qt::StringLiterals;
using namespace amvon;
using namespace amvon::tests;
using Slides = QList<QStringList>;

class LyricsTests : public QObject {
    Q_OBJECT
    static LyricDeck parse(const QString &t, const std::function<void(LyricOptions &)> &change = {}, const QString &second = {}) { LyricOptions o; if (change) change(o); return lyrics::parse(t, second, o); }
    static QStringList names(const LyricDeck &d) { QStringList l; for (const auto &s : d.sections) l.append(s.name); return l; }
private slots:
    void blankLinesDivideSlides()
    {
        const auto d = parse(u"one\ntwo\n\nthree\n\n\n\nfour\n"_s);
        QCOMPARE(names(d), QStringList{u"Verse 1"_s});
        QCOMPARE(d.sections[0].slides, Slides({{u"one\ntwo"_s}, {u"three"_s}, {u"four"_s}}));
        QVERIFY(!d.order && !d.title);
        QVERIFY(parse(u" \n\n "_s).sections.isEmpty());
        QCOMPARE(parse(u"a\r\nb\r\n\r\nc"_s).sections[0].slides, Slides({{u"a\nb"_s}, {u"c"_s}}));
    }
    void groupNamesAreRecognised_data()
    {
        QTest::addColumn<QString>("line");
        QTest::addColumn<int>("kind");
        QTest::addColumn<int>("number");
        QTest::newRow("Verse 2") << u"Verse 2"_s << int(SectionKind::Verse) << 2;
        QTest::newRow("[Chorus]") << u"[Chorus]"_s << int(SectionKind::Chorus) << -1;
        QTest::newRow("VERSE 1:") << u"VERSE 1:"_s << int(SectionKind::Verse) << 1;
        QTest::newRow("Bridge x2") << u"Bridge x2"_s << int(SectionKind::Bridge) << -1;
        QTest::newRow("(Pre-Chorus)") << u"(Pre-Chorus)"_s << int(SectionKind::PreChorus) << -1;
        QTest::newRow("2nd verse") << u"2nd verse"_s << int(SectionKind::Verse) << 2;
        QTest::newRow("C2") << u"C2"_s << int(SectionKind::Chorus) << 2;
        QTest::newRow("Outro") << u"Outro"_s << int(SectionKind::Ending) << -1;
        QTest::newRow("Куплет 1") << u"Куплет 1"_s << int(SectionKind::Verse) << 1;
        QTest::newRow("1 куплет") << u"1 куплет"_s << int(SectionKind::Verse) << 1;
        QTest::newRow("2-й куплет:") << u"2-й куплет:"_s << int(SectionKind::Verse) << 2;
        QTest::newRow("Припев:") << u"Припев:"_s << int(SectionKind::Chorus) << -1;
        QTest::newRow("ПРИПЕВ 2 раза") << u"ПРИПЕВ 2 раза"_s << int(SectionKind::Chorus) << -1;
        QTest::newRow("Предприпев") << u"Предприпев"_s << int(SectionKind::PreChorus) << -1;
        QTest::newRow("Бридж") << u"Бридж"_s << int(SectionKind::Bridge) << -1;
        QTest::newRow("[П]") << u"[П]"_s << int(SectionKind::Chorus) << -1;
        QTest::newRow("Проигрыш") << u"Проигрыш"_s << int(SectionKind::Interlude) << -1;
        QTest::newRow("Вступление") << u"Вступление"_s << int(SectionKind::Intro) << -1;
        QTest::newRow("Концовка") << u"Концовка"_s << int(SectionKind::Ending) << -1;
        QTest::newRow("Տուն 1") << u"Տուն 1"_s << int(SectionKind::Verse) << 1;
        QTest::newRow("Կրկներգ") << u"Կրկներգ"_s << int(SectionKind::Chorus) << -1;
        QTest::newRow("1-ին տուն") << u"1-ին տուն"_s << int(SectionKind::Verse) << 1;
        QTest::newRow("Նախակրկներգ") << u"Նախակրկներգ"_s << int(SectionKind::PreChorus) << -1;
        QTest::newRow("Կամուրջ:") << u"Կամուրջ:"_s << int(SectionKind::Bridge) << -1;
    }
    void groupNamesAreRecognised()
    {
        QFETCH(QString, line); QFETCH(int, kind); QFETCH(int, number);
        const auto h = lyrics::header(line);
        QVERIFY(h);
        QCOMPARE(int(h->kind), kind);
        QCOMPARE(h->number.value_or(-1), number);
        QCOMPARE(h->rest, QString());
    }
    void ordinaryLinesAreNotGroups() { for (const auto &l : {u"Мост над рекой широкой"_s, u"Verses are read aloud"_s, u"Припевая весело"_s, u"I walk alone"_s, u"к тебе"_s, u"The bridge is long"_s, u"a"_s, u"п"_s}) QVERIFY2(!lyrics::header(l, false), qPrintable(l)); }
    void groupsTitleAndRepeats()
    {
        const auto d = parse(u"Morning walk\n\nVerse 1\nfirst\n\nsecond\n\nChorus\nsing along\n\nVerse 2\nthird\n\nChorus"_s);
        QCOMPARE(d.title, std::optional(u"Morning walk"_s));
        QCOMPARE(names(d), QStringList({u"Verse 1"_s, u"Chorus"_s, u"Verse 2"_s}));
        QCOMPARE(d.sections[0].slides, Slides({{u"first"_s}, {u"second"_s}}));
        QCOMPARE(d.order, std::optional(QList<int>({0, 1, 2, 1})));
        const auto written = parse(u"Припев:\nпоём\n\nКуплет\nидём\n\nПрипев:\nпоём\n\nКуплет\nбежим"_s);
        QCOMPARE(names(written), QStringList({u"Chorus"_s, u"Verse 1"_s, u"Verse 2"_s}));
        QCOMPARE(written.order, std::optional(QList<int>({0, 1, 0, 2})));
        const auto inLine = parse(u"1. First line\nmore\n\n2. Second line\n\nChorus: together"_s);
        QCOMPARE(names(inLine), QStringList({u"Verse 1"_s, u"Verse 2"_s, u"Chorus"_s}));
        QCOMPARE(inLine.sections[0].slides, Slides({{u"First line\nmore"_s}}));
        QCOMPARE(inLine.sections[2].slides, Slides({{u"together"_s}}));
        const auto different = parse(u"Chorus\none\n\nChorus\ntwo"_s);
        QCOMPARE(names(different), QStringList({u"Chorus"_s, u"Chorus 2"_s}));
        QVERIFY(!different.order);
        QCOMPARE(parse(u"Verse 1\nfirst"_s, [](auto &o) { o.recognisesGroups = false; }).sections[0].slides, Slides({{u"Verse 1\nfirst"_s}}));
    }
    void linesPerSlide()
    {
        QCOMPARE(parse(u"1a\n2a\n3a\n4a\n5a"_s, [](auto &o) { o.linesPerSlide = 2; }).sections[0].slides, Slides({{u"1a\n2a"_s}, {u"3a\n4a"_s}, {u"5a"_s}}));
        QCOMPARE(parse(u"один\nдва\nтри\nчетыре\nմեկ\nերկու"_s, [](auto &o) { o.twoLanguages = true; o.linesPerSlide = 2; }).sections[0].slides, Slides({{u"один\nдва"_s, u"մեկ"_s}, {u"три\nчетыре"_s, u"երկու"_s}}));
    }
    void twoLanguagesInEveryPairing()
    {
        using P = LyricOptions::Pairing;
        const Slides want{{u"раз\nдва"_s, u"մեկ\nերկու"_s}, {u"три"_s, u"երեք"_s}};
        auto with = [](P p) { return [p](LyricOptions &o) { o.twoLanguages = true; o.pairing = p; }; };
        QCOMPARE(parse(u"раз\nдва\nմեկ\nերկու\n\nтри\n\nերեք"_s, with(P::Alphabet)).sections[0].slides, want);
        QCOMPARE(parse(u"раз\nմեկ\nдва\nերկու\n\nтри\nերեք"_s, with(P::Lines)).sections[0].slides, want);
        QCOMPARE(parse(u"раз\nдва\n\nմեկ\nերկու\n\nтри\n\nերեք"_s, with(P::Blocks)).sections[0].slides, want);
        const auto d = parse(u"раз\nдва\n\nтри"_s, with(P::Separate), u"մեկ\nերկու\n\nերեք"_s);
        QCOMPARE(d.sections[0].slides, want);
        QCOMPARE(d.boxes, QStringList({u"Original"_s, u"Armenian"_s}));
        // Groups of the second text are matched by name, not by place.
        const auto g = parse(u"Куплет 1\nраз\n\nПрипев\nдва"_s, with(P::Separate), u"Կրկներգ\nերկու\n\nՏուն 1\nմեկ"_s);
        QCOMPARE(g.sections[0].slides, Slides({{u"раз"_s, u"մեկ"_s}}));
        QCOMPARE(g.sections[1].slides, Slides({{u"два"_s, u"երկու"_s}}));
        // A Latin word does not move a Russian line to the other box.
        QCOMPARE(parse(u"раз\nմեկ\n\nдва\nերկու 2x"_s, with(P::Alphabet)).sections[0].slides, Slides({{u"раз"_s, u"մեկ"_s}, {u"два"_s, u"երկու 2x"_s}}));
    }
    void deckBecomesAPresentation()
    {
        const QList<NamedColor> groups{{u"Verse"_s, ProColor(1, 0, 0), {}}, {u"Chorus"_s, ProColor(0, 1, 0), u"C"_s}};
        const auto d = parse(u"Verse 1\nраз\nմեկ\n\nChorus\nдва\nերկու\n\nVerse 1"_s, [](auto &o) { o.twoLanguages = true; });
        const auto p = ProPresentation::parse(DeckBuilder({}, groups).presentation(u"Song"_s, d).encoded());
        QVERIFY(p);
        QCOMPARE(p->name(), u"Song"_s);
        QCOMPARE(p->groups.size(), 2);
        QCOMPARE(p->groups[0].name(), u"Verse 1"_s);
        QVERIFY(p->groups[0].color() == ProColor(1, 0, 0));
        QCOMPARE(p->groups[1].hotKey(), std::optional(3));
        QCOMPARE(p->arrangements.size(), 1);
        QCOMPARE(texts(*p), Slides({{u"раз"_s, u"մեկ"_s}, {u"два"_s, u"երկու"_s}, {u"раз"_s, u"մեկ"_s}}));
        QSet<QString> ids;
        for (const auto &c : p->cues) for (const auto &e : c.slide()->elements()) ids.insert(e.id());
        QCOMPARE(ids.size(), 4);
        QCOMPARE(p->cues[0].slide()->elements()[1].name(), u"Armenian"_s);
    }
};
AMVON_TEST(LyricsTests)
#include "LyricsTests.moc"
