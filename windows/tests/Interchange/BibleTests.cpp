#include "Interchange/Bible/ArmenianLatin.h"
#include "Interchange/Bible/BibleSearch.h"
#include "Interchange/Bible/ReferenceParser.h"
#include "Support.h"

using namespace Qt::StringLiterals;
using namespace amvon;
using namespace amvon::tests;

static QString one(const QString &s) { QStringList l; for (const auto &p : references::parse(s).passages) l.append(p.book + u' ' + p.numbers()); return l.join(u" | "); }

class BibleReferenceTests : public QObject {
    Q_OBJECT
private slots:
    void areUnderstood_data()
    {
        QTest::addColumn<QString>("typed");
        QTest::addColumn<QString>("meant");
        QTest::newRow("John 3:16") << u"John 3:16"_s << u"JHN 3:16"_s;
        QTest::newRow("john 3:16-18") << u"john 3:16-18"_s << u"JHN 3:16–18"_s;
        QTest::newRow("Jn 3.16") << u"Jn 3.16"_s << u"JHN 3:16"_s;
        QTest::newRow("John 3 16") << u"John 3 16"_s << u"JHN 3:16"_s;
        QTest::newRow("1 Cor 13:4-7,13") << u"1 Cor 13:4-7,13"_s << u"1CO 13:4–7, 13"_s;
        QTest::newRow("1Cor 13:4–7; 14:1") << u"1Cor 13:4–7; 14:1"_s << u"1CO 13:4–7; 14:1"_s;
        QTest::newRow("I Cor. 13") << u"I Cor. 13"_s << u"1CO 13"_s;
        QTest::newRow("III John 4") << u"III John 4"_s << u"3JN 1:4"_s;
        QTest::newRow("1st Corinthians 2:9") << u"1st Corinthians 2:9"_s << u"1CO 2:9"_s;
        QTest::newRow("Psalm 23") << u"Psalm 23"_s << u"PSA 23"_s;
        QTest::newRow("Ps 1-3") << u"Ps 1-3"_s << u"PSA 1–3"_s;
        QTest::newRow("Song of Songs 2:1") << u"Song of Songs 2:1"_s << u"SNG 2:1"_s;
        QTest::newRow("Jude 3") << u"Jude 3"_s << u"JUD 1:3"_s;
        QTest::newRow("Jude 3-5") << u"Jude 3-5"_s << u"JUD 1:3–5"_s;
        QTest::newRow("Jude 1:3") << u"Jude 1:3"_s << u"JUD 1:3"_s;
        QTest::newRow("John 3:36-4:2") << u"John 3:36-4:2"_s << u"JHN 3:36–4:2"_s;
        QTest::newRow("John 3:16; Rom 5:8") << u"John 3:16; Rom 5:8"_s << u"JHN 3:16 | ROM 5:8"_s;
        QTest::newRow("John 3:16-") << u"John 3:16-"_s << u"JHN 3:16–"_s;
        QTest::newRow("Revelation 1:1") << u"Revelation 1:1"_s << u"REV 1:1"_s;
        QTest::newRow("Gospel of John 3:16") << u"Gospel of John 3:16"_s << u"JHN 3:16"_s;
        QTest::newRow("Philemon 6") << u"Philemon 6"_s << u"PHM 1:6"_s;
        QTest::newRow("1 John 1:9") << u"1 John 1:9"_s << u"1JN 1:9"_s;
        QTest::newRow("Ин. 3:16–18") << u"Ин. 3:16–18"_s << u"JHN 3:16–18"_s;
        QTest::newRow("Ин 3, 16") << u"Ин 3, 16"_s << u"JHN 3:16"_s;
        QTest::newRow("От Иоанна 3:16") << u"От Иоанна 3:16"_s << u"JHN 3:16"_s;
        QTest::newRow("Евангелие от Иоанна 3:16") << u"Евангелие от Иоанна 3:16"_s << u"JHN 3:16"_s;
        QTest::newRow("Иоан. 3:16") << u"Иоан. 3:16"_s << u"JHN 3:16"_s;
        QTest::newRow("1 Кор. 13:4-7,13") << u"1 Кор. 13:4-7,13"_s << u"1CO 13:4–7, 13"_s;
        QTest::newRow("1-е Коринфянам 13") << u"1-е Коринфянам 13"_s << u"1CO 13"_s;
        QTest::newRow("Первое послание к Коринфянам 13:1") << u"Первое послание к Коринфянам 13:1"_s << u"1CO 13:1"_s;
        QTest::newRow("1 Ин 4:8") << u"1 Ин 4:8"_s << u"1JN 4:8"_s;
        QTest::newRow("Псалом 22") << u"Псалом 22"_s << u"PSA 22"_s;
        QTest::newRow("Пс.22:1-3") << u"Пс.22:1-3"_s << u"PSA 22:1–3"_s;
        QTest::newRow("псалтирь 118:1") << u"псалтирь 118:1"_s << u"PSA 118:1"_s;
        QTest::newRow("Песнь Песней 2:1") << u"Песнь Песней 2:1"_s << u"SNG 2:1"_s;
        QTest::newRow("Быт 1") << u"Быт 1"_s << u"GEN 1"_s;
        QTest::newRow("1 Царств 3:10") << u"1 Царств 3:10"_s << u"1SA 3:10"_s;
        QTest::newRow("3 Царств 3") << u"3 Царств 3"_s << u"1KI 3"_s;
        QTest::newRow("Мф 5:3-12") << u"Мф 5:3-12"_s << u"MAT 5:3–12"_s;
        QTest::newRow("Откр 21:4") << u"Откр 21:4"_s << u"REV 21:4"_s;
        QTest::newRow("Иуды 3") << u"Иуды 3"_s << u"JUD 1:3"_s;
        QTest::newRow("Филиппийцам 4:13") << u"Филиппийцам 4:13"_s << u"PHP 4:13"_s;
        QTest::newRow("Деян. 2:42") << u"Деян. 2:42"_s << u"ACT 2:42"_s;
        QTest::newRow("Иис. Нав. 1:9") << u"Иис. Нав. 1:9"_s << u"JOS 1:9"_s;
        QTest::newRow("Հովհաննես 3:16") << u"Հովհաննես 3:16"_s << u"JHN 3:16"_s;
        QTest::newRow("Սաղմոս 22") << u"Սաղմոս 22"_s << u"PSA 22"_s;
        QTest::newRow("1 Կորնթացիներին 13:4") << u"1 Կորնթացիներին 13:4"_s << u"1CO 13:4"_s;
    }
    void areUnderstood() { QFETCH(QString, typed); QFETCH(QString, meant); QCOMPARE(one(typed), meant); }
    void nonsenseIsNot() { for (const auto &s : {u""_s, u"hello world"_s, u"3:16"_s, u"John 3:16-14"_s, u"John 3:x"_s, u"river 5"_s, u"John 0"_s, u"Иоанна 3:99999"_s}) QCOMPARE(one(s), QString()); }
    void namesOfTheTranslationAndBeginnings()
    {
        const QList<Passage> want{{u"PSA"_s, {Passage::Range{{5, 2}, {5, 2}}}}};
        QCOMPARE(references::parse(u"Гимны 5:2"_s, {{u"Гимны"_s, u"PSA"_s}}).passages, want);
        QCOMPARE(references::parse(u"Ju"_s).suggestions, QStringList({u"JDG"_s, u"JUD"_s, u"JDT"_s}));
        QCOMPARE(references::parse(u"Матф"_s).passages, QList<Passage>({{u"MAT"_s, {}}}));
        QCOMPARE(references::parse(u"Colo 1:1"_s).passages.value(0).book, u"COL"_s);
    }
    void everyBookIsFoundByItsNames()
    {
        for (const auto &b : BibleBook::all()) for (const auto &n : b.names()) QCOMPARE(BibleBook::find(n).code, b.code);
        QCOMPARE(BibleBook::all().size(), 84);
        QCOMPARE(BibleBook::number(43)->code, u"JHN"_s);
        QCOMPARE(BibleBook::number(66)->code, u"REV"_s);
    }
    void psalmNumbers()
    {
        const Bible h = FakeBible::psalms({{3, 8}, {9, 20}, {10, 18}, {23, 6}, {51, 19}, {114, 8}, {115, 18}, {116, 19}, {147, 20}}), g = FakeBible::psalms({{3, 9}, {9, 39}, {22, 6}, {50, 21}, {113, 26}, {114, 9}, {115, 10}, {146, 11}, {147, 9}}, u"ru"_s);
        QVERIFY(g.usesGreekPsalms() && !h.usesGreekPsalms());
        const QList<std::pair<VerseAddress, VerseAddress>> same{{{1, 1}, {1, 1}}, {{3, 1}, {3, 2}}, {{9, 1}, {9, 2}}, {{10, 1}, {9, 22}}, {{10, 18}, {9, 39}}, {{23, 1}, {22, 1}}, {{51, 1}, {50, 3}}, {{114, 1}, {113, 1}}, {{115, 1}, {113, 9}}, {{116, 1}, {114, 1}}, {{116, 10}, {115, 1}}, {{147, 1}, {146, 1}}, {{147, 12}, {147, 1}}, {{150, 6}, {150, 6}}};
        for (const auto &[x, y] : same) { QVERIFY(psalms::map(x, h, g) == y); QVERIFY(psalms::map(y, g, h) == x); }
        QVERIFY(psalms::map({23, 4}, h, h) == VerseAddress(23, 4));
    }
    void versesOfAPassage()
    {
        const Bible b = FakeBible::john();
        auto verses = [&](const QString &s) { return b.verses(references::parse(s).passages.value(0)); };
        QCOMPARE(verses(u"John 3:16-18"_s).size(), 3);
        QCOMPARE(verses(u"John 3:16-18"_s)[2].verse.number, 18);
        QCOMPARE(verses(u"John 3:19-4:2"_s).size(), 4);
        QVERIFY(verses(u"John 3:19-4:2"_s)[2].address == VerseAddress(4, 1));
        QCOMPARE(verses(u"John 4"_s).size(), 5);
        QCOMPARE(verses(u"John 1-4"_s).size(), 27);
        QCOMPARE(verses(u"John 1-999"_s).size(), 27);
        QCOMPARE(verses(u"John 3:18-"_s).size(), 3);
        QVERIFY(verses(u"John 9"_s).isEmpty() && verses(u"Rom 1"_s).isEmpty());
    }
};
AMVON_TEST(BibleReferenceTests)

class ArmenianTests : public QObject {
    Q_OBJECT
    const Bible names = FakeBible::armenian();
    const BookFinder finder{names};
    const QStringList words = u"Աստված Աստուած Հիսուս Յիսուս սեր խոսք խօսք հոգի ճշմարտություն լույս լոյս մեծ ոչ եւ կյանք ջուր շնորհք ընկեր հայր այս սենեակ ձեր փրկիչ երկիր ուրախ հաւատք ծառայ որդի"_s.split(u' ');
    static QStringList around(const QStringList &w) { QStringList l; for (const auto &x : w) l.append(u"այնտեղ «"_s + x + u"», մոտ"_s); return l; }
    const BibleSearch search{FakeBible::one(around(words))};
    static QList<int> verses(const BibleSearch::Result &r) { QList<int> l; for (const auto &h : r.hits) l.append(h.address.verse); return l; }
    static QStringList codes(const QList<BookFinder::Match> &m) { QStringList l; for (const auto &x : m) l.append(x.code); return l; }
private slots:
    void oldAndNew_data()
    {
        QTest::addColumn<QString>("old");
        QTest::addColumn<QString>("now");
        QTest::newRow("Աստված") << u"Աստուած"_s << u"Աստված"_s;
        QTest::newRow("մոտ") << u"մօտ"_s << u"մոտ"_s;
        QTest::newRow("լույս") << u"լոյս"_s << u"լույս"_s;
        QTest::newRow("Հիսուս") << u"Յիսուս"_s << u"Հիսուս"_s;
        QTest::newRow("գյուղ") << u"գիւղ"_s << u"գյուղ"_s;
        QTest::newRow("արև") << u"արեւ"_s << u"արև"_s;
        QTest::newRow("սենյակ") << u"սենեակ"_s << u"սենյակ"_s;
        QTest::newRow("յոթը") << u"եօթը"_s << u"յոթը"_s;
        QTest::newRow("ծառա") << u"ծառայ"_s << u"ծառա"_s;
        QTest::newRow("պատիվ") << u"պատիւ"_s << u"պատիվ"_s;
        QTest::newRow("հովիվներ") << u"հովիւներ"_s << u"հովիվներ"_s;
        QTest::newRow("արյուն") << u"արիւն"_s << u"արյուն"_s;
        QTest::newRow("տվեց") << u"տուեց"_s << u"տվեց"_s;
        QTest::newRow("Եվա") << u"Եւա"_s << u"Եվա"_s;
        QTest::newRow("սեր") << u"սէր"_s << u"սեր"_s;
        QTest::newRow("և") << u"եւ"_s << u"և"_s;
        QTest::newRow("Հովհաննես") << u"Յովհաննէս"_s << u"Հովհաննես"_s;
        QTest::newRow("քրիստոնյա") << u"քրիստոնեայ"_s << u"քրիստոնյա"_s;
        QTest::newRow("ձևով") << u"ձեւով"_s << u"ձևով"_s;
    }
    void oldAndNew()
    {
        QFETCH(QString, old); QFETCH(QString, now);
        QCOMPARE(BibleSearch::fold(old), BibleSearch::fold(now));
        const BibleSearch s(FakeBible::one({u"այստեղ "_s + old + u", ուրեմն"_s, u"այնտեղ "_s + now + u"։"_s, u"ուրիշ"_s}));
        for (const auto &q : {old, now, u'"' + old + u'"', now.toUpper()}) QCOMPARE(verses(s.search(q)), QList<int>({1, 2}));
        // While it is being typed, from the third letter on, the word stays found in its own spelling.
        for (const auto &[w, v] : {std::pair{old, 1}, std::pair{now, 2}}) for (int n = 3; n <= w.size(); ++n) {
            const QString p = w.left(n);
            if (p.endsWith(u'ո') || p.endsWith(u'Ո')) continue;
            QVERIFY2(verses(s.search(p)).contains(v), qPrintable(p));
        }
    }
    void differentWordsStayApart() { for (const auto &[a, b] : {std::pair{u"հոգի"_s, u"հող"_s}, std::pair{u"սեր"_s, u"սար"_s}, std::pair{u"մոտ"_s, u"մատ"_s}}) QVERIFY(BibleSearch::fold(a) != BibleSearch::fold(b)); }
    void booksInEitherSpelling() { for (const auto &[n, c] : {std::pair{u"Յովհաննէս 3:16"_s, u"JHN"_s}, std::pair{u"Հով 3:16"_s, u"JHN"_s}, std::pair{u"1 Հով 1:1"_s, u"1JN"_s}, std::pair{u"Յովել 1:1"_s, u"JOL"_s}, std::pair{u"Ղեւտացիս 1"_s, u"LEV"_s}}) QCOMPARE(references::parse(n).passages.value(0).book, c); }

    void latinBooks_data()
    {
        QTest::addColumn<QString>("code");
        QTest::addColumn<QString>("typed");
        QTest::newRow("PSA") << u"PSA"_s << u"saxmos saghmos Saxmos SAGHMOS sakhmos saxm sagm saxmosner sax"_s;
        QTest::newRow("GEN") << u"GEN"_s << u"cnndoc tsnndots cnndots tsnndoc cndoc tsnendots cnn"_s;
        QTest::newRow("EXO") << u"EXO"_s << u"elq yelq elk yelk"_s;
        QTest::newRow("LEV") << u"LEV"_s << u"ghevtakan xevtakan ghevtacis xevtacis levtacis"_s;
        QTest::newRow("JOS") << u"JOS"_s << u"hesu hesou"_s;
        QTest::newRow("JDG") << u"JDG"_s << u"datavorner datavorac datavorats dat"_s;
        QTest::newRow("RUT") << u"RUT"_s << u"hrut hrout hrrut"_s;
        QTest::newRow("1SA") << u"1SA"_s << u"1tagavorac 1 t'agavorac 1thagavorats"_s;
        QTest::newRow("1KI") << u"1KI"_s << u"3tagavorac 3tag"_s;
        QTest::newRow("2CH") << u"2CH"_s << u"2mnacordac 2mnatsordats 2mnac"_s;
        QTest::newRow("EZR") << u"EZR"_s << u"ezras yezras"_s;
        QTest::newRow("NEH") << u"NEH"_s << u"neemia neyemia"_s;
        QTest::newRow("EST") << u"EST"_s << u"ester yester esther"_s;
        QTest::newRow("JOB") << u"JOB"_s << u"hob"_s;
        QTest::newRow("PRO") << u"PRO"_s << u"arakner aracner arakac arrakats"_s;
        QTest::newRow("ECC") << u"ECC"_s << u"joxovox zhoxovox zhoghovogh joghovogh"_s;
        QTest::newRow("SNG") << u"SNG"_s << u"erg yerg ergergoc yergyergots"_s;
        QTest::newRow("ISA") << u"ISA"_s << u"esayi yesayi esai yesai"_s;
        QTest::newRow("JER") << u"JER"_s << u"eremia yeremia yeremya"_s;
        QTest::newRow("LAM") << u"LAM"_s << u"oghb voghb voxb oxb"_s;
        QTest::newRow("EZK") << u"EZK"_s << u"ezekiel yezekiel"_s;
        QTest::newRow("DAN") << u"DAN"_s << u"daniel daniyel"_s;
        QTest::newRow("HOS") << u"HOS"_s << u"osee ovsee"_s;
        QTest::newRow("JOL") << u"JOL"_s << u"hovel"_s;
        QTest::newRow("AMO") << u"AMO"_s << u"amos amovs"_s;
        QTest::newRow("OBA") << u"OBA"_s << u"abdia abdya"_s;
        QTest::newRow("JON") << u"JON"_s << u"hovnan"_s;
        QTest::newRow("MIC") << u"MIC"_s << u"miqia mikia miqya"_s;
        QTest::newRow("NAM") << u"NAM"_s << u"naum"_s;
        QTest::newRow("HAB") << u"HAB"_s << u"ambakum ambakoum"_s;
        QTest::newRow("ZEP") << u"ZEP"_s << u"sofonia soponia sophonia"_s;
        QTest::newRow("HAG") << u"HAG"_s << u"ange"_s;
        QTest::newRow("ZEC") << u"ZEC"_s << u"zaqaria zakaria"_s;
        QTest::newRow("MAL") << u"MAL"_s << u"maghaqia maxakia malakia"_s;
        QTest::newRow("MAT") << u"MAT"_s << u"matteos mateos mattheos matevos mat"_s;
        QTest::newRow("MRK") << u"MRK"_s << u"markos mar"_s;
        QTest::newRow("LUK") << u"LUK"_s << u"ghukas xukas ghoukas lukas gukas"_s;
        QTest::newRow("JHN") << u"JHN"_s << u"hovhannes hovhanes hov"_s;
        QTest::newRow("ACT") << u"ACT"_s << u"gorcq gortsq gortsk gorck gorts"_s;
        QTest::newRow("ROM") << u"ROM"_s << u"hromeaciner hromeatsis hromeacis hrom"_s;
        QTest::newRow("1CO") << u"1CO"_s << u"1kornt 1korntacis 1kornthatsis 1kor"_s;
        QTest::newRow("GAL") << u"GAL"_s << u"gaghatacis gaxatacis galatacis"_s;
        QTest::newRow("EPH") << u"EPH"_s << u"epesacis efesatsis yepesacis"_s;
        QTest::newRow("PHP") << u"PHP"_s << u"pilippecis filippecis filipecis philippetsis"_s;
        QTest::newRow("COL") << u"COL"_s << u"koghosacis kolosacis koxosacis"_s;
        QTest::newRow("1TH") << u"1TH"_s << u"1tesaghonikecis 1tesaxon"_s;
        QTest::newRow("2TI") << u"2TI"_s << u"2timoteos 2timot'eos"_s;
        QTest::newRow("TIT") << u"TIT"_s << u"titos"_s;
        QTest::newRow("PHM") << u"PHM"_s << u"filimon pilimon"_s;
        QTest::newRow("HEB") << u"HEB"_s << u"ebrayecis yebrayecis yebrayetsis ebraecis"_s;
        QTest::newRow("JAS") << u"JAS"_s << u"hakobos hagopos"_s;
        QTest::newRow("2PE") << u"2PE"_s << u"2petros 2bedros 2pet"_s;
        QTest::newRow("3JN") << u"3JN"_s << u"3hovhannes 3hov"_s;
        QTest::newRow("JUD") << u"JUD"_s << u"huda houda"_s;
        QTest::newRow("REV") << u"REV"_s << u"haytnutyun haytnutiun hajtnutjun haytnut hayt"_s;
    }
    void latinBooks() { QFETCH(QString, code); QFETCH(QString, typed); for (const auto &t : typed.split(u' ')) QVERIFY2(codes(finder.find(t)).value(0) == code, qPrintable(t + u": "_s + codes(finder.find(t)).join(u' '))); }
    void namesAsTheyAreTyped()
    {
        // From the second letter on the book is there, among others at first.
        for (const auto &[name, code] : {std::pair{u"saghmos"_s, u"PSA"_s}, std::pair{u"ghukas"_s, u"LUK"_s}, std::pair{u"tsnndots"_s, u"GEN"_s}, std::pair{u"hovhannes"_s, u"JHN"_s}, std::pair{u"gortsq"_s, u"ACT"_s}, std::pair{u"haytnutyun"_s, u"REV"_s}})
            for (int n = 2; n <= name.size(); ++n) QVERIFY2(codes(finder.find(name.left(n))).contains(code), qPrintable(name.left(n)));
        QCOMPARE(finder.find(u"saxmos"_s).value(0).said, QString());
        QCOMPARE(codes(finder.find(u"1 tagavorac"_s)), QStringList{u"1SA"_s});
        QCOMPARE(codes(finder.find(u"tagavorac"_s)), QStringList({u"1SA"_s, u"2SA"_s, u"1KI"_s, u"2KI"_s}));
        QCOMPARE(codes(finder.find(u"erkrord petros"_s)).value(0), u"2PE"_s);
        QCOMPARE(codes(finder.find(u"Matteosi avetaran"_s)).value(0), u"MAT"_s);
        QCOMPARE(codes(finder.find(u"yerg yergoc"_s)).value(0), u"SNG"_s);
        for (const auto &t : {u"river"_s, u"xyz"_s, u"hello"_s}) QVERIFY2(finder.find(t).isEmpty(), qPrintable(t));
    }
    void otherLanguagesStay()
    {
        Bible russian = names;
        russian.language = u"ru"_s;
        for (int i = 0; i < 66; ++i) {
            const auto &b = BibleBook::all()[i];
            russian.books[i].name = b.russian[0];
            for (const auto &n : b.names()) QVERIFY2(codes(finder.find(n)).value(0) == b.code, qPrintable(n));
        }
        // In a Russian text, Armenian in Latin letters is only tried when the name means nothing else.
        const BookFinder ru(russian);
        QCOMPARE(codes(ru.find(u"ha"_s)), QStringList({u"HAB"_s, u"HAG"_s}));
        QCOMPARE(codes(ru.find(u"saxmos"_s)), QStringList{u"PSA"_s});
        QCOMPARE(ru.find(u"saxmos"_s)[0].said, u"Սաղմոս"_s);
        QCOMPARE(codes(ru.find(u"gc"_s)).value(0), u"PSA"_s);
        QCOMPARE(codes(ru.find(u"by"_s)).value(0), u"JHN"_s);
    }
    void latinWords_data()
    {
        QTest::addColumn<QString>("typed");
        QTest::addColumn<QList<int>>("found");
        QTest::newRow("astvac astvats asdvadz astv") << u"astvac astvats asdvadz astv"_s << QList<int>{1, 2};
        QTest::newRow("hisus hisous jisus") << u"hisus hisous jisus"_s << QList<int>{3, 4};
        QTest::newRow("ser") << u"ser"_s << QList<int>{5};
        QTest::newRow("xosq khosk xosk") << u"xosq khosk xosk"_s << QList<int>{6, 7};
        QTest::newRow("hogi") << u"hogi"_s << QList<int>{8};
        QTest::newRow("chshmartutyun chishmartutyun jshmartutyun") << u"chshmartutyun chishmartutyun jshmartutyun"_s << QList<int>{9};
        QTest::newRow("luys louys loys lujs") << u"luys louys loys lujs"_s << QList<int>{10, 11};
        QTest::newRow("mec mets") << u"mec mets"_s << QList<int>{12};
        QTest::newRow("voch") << u"voch"_s << QList<int>{13};
        QTest::newRow("ev yev") << u"ev yev"_s << QList<int>{14};
        QTest::newRow("kyanq kyank kjanq") << u"kyanq kyank kjanq"_s << QList<int>{15};
        QTest::newRow("jur djur") << u"jur djur"_s << QList<int>{16};
        QTest::newRow("shnorhq shnork") << u"shnorhq shnork"_s << QList<int>{17};
        QTest::newRow("ynker enker @nker nker") << u"ynker enker @nker nker"_s << QList<int>{18};
        QTest::newRow("hayr hajr") << u"hayr hajr"_s << QList<int>{19};
        QTest::newRow("ays") << u"ays"_s << QList<int>{20};
        QTest::newRow("senyak") << u"senyak"_s << QList<int>{21};
        QTest::newRow("dzer") << u"dzer"_s << QList<int>{22};
        QTest::newRow("prkich phrkich frkich") << u"prkich phrkich frkich"_s << QList<int>{23};
        QTest::newRow("erkir yerkir") << u"erkir yerkir"_s << QList<int>{24};
        QTest::newRow("urax ourakh urakh") << u"urax ourakh urakh"_s << QList<int>{25};
        QTest::newRow("havatq hawatk") << u"havatq hawatk"_s << QList<int>{26};
        QTest::newRow("carra tsara") << u"carra tsara"_s << QList<int>{27};
        QTest::newRow("vordi ordi") << u"vordi ordi"_s << QList<int>{28};
    }
    void latinWords()
    {
        QFETCH(QString, typed); QFETCH(QList<int>, found);
        for (const auto &t : typed.split(u' ')) {
            QVERIFY2(verses(search.search(t)) == found, qPrintable(t));
            for (const int v : found) {
                QList<bool> marks;
                for (const auto &w : BibleSearch::marks(u"այնտեղ «"_s + words[v - 1] + u"», մոտ"_s, t)) marks.append(w.found);
                QVERIFY2(marks == QList<bool>({false, true, false}), qPrintable(t));
            }
        }
    }
    void severalWords()
    {
        auto total = [&](const QString &q, const QString &book = {}) { return search.search(q, book).total; };
        QCOMPARE(total(u"aynteghser mot"_s), 0);
        QCOMPARE(verses(search.search(u"ayntegh ser"_s)), QList<int>{5});
        QCOMPARE(verses(search.search(u"սեր mot"_s)), QList<int>{5});
        QCOMPARE(total(u"ser, mot"_s), 1);
        QCOMPARE(total(u"\"ayntex ser\""_s), 1);
        QCOMPARE(total(u"\"ser ayntex\""_s), 0);
        QCOMPARE(total(u"\"aynte ser\""_s), 0);
        QCOMPARE(total(u"ayntex"_s, u"GEN"_s), words.size());
        QCOMPARE(total(u"ayntex"_s, u"EXO"_s), 0);
        QCOMPARE(search.search(u"ayntex"_s, {}, 3).hits.size(), 3);
        QCOMPARE(total(u"qwrtplk"_s), 0);
        QCOMPARE(total(u"hogi 5"_s), 0);
    }
    void whatIsLatin()
    {
        QCOMPARE(latin::typed(u"Šnorh"), std::optional<QByteArray>("shnorh"));
        QCOMPARE(latin::typed(u"t'agavor"), std::optional<QByteArray>("tagavor"));
        QVERIFY(!latin::typed(u"սեր") && !latin::typed(u"любовь") && !latin::typed(u"12"));
        QVERIFY(latin::fit("sag", u"սաղմոս") == latin::Fit::Opens);
        QVERIFY(latin::fit("saxmos", u"սաղմոս") == latin::Fit::Whole);
        QVERIFY(latin::fit("saxm", u"սաղմոս") == latin::Fit::Begins);
        QVERIFY(latin::fit("saxmosik", u"սաղմոս") == latin::Fit::None);
    }
    void psalmsTypedByAnotherTradition()
    {
        Bible hebrew = FakeBible::psalms({{9, 20}, {10, 18}, {23, 6}, {51, 19}, {114, 8}, {115, 18}, {116, 19}, {147, 20}}, u"hy"_s);
        hebrew.books[0].name = u"Սաղմոս"_s;
        auto here = [](const QString &s, const Bible &b) { const auto r = references::parse(s, {{b.books[0].name, b.books[0].code}}); const auto p = psalms::typed(r.passages.value(0), r.names.value(0), b); return p ? p->numbers() : QString(); };
        for (const auto &[a, b] : {std::pair{u"Псалом 22"_s, u"23"_s}, std::pair{u"Пс 22:1"_s, u"23:1"_s}, std::pair{u"Пс. 22:4-6"_s, u"23:4–6"_s}, std::pair{u"Псалом 50:3"_s, u"51:1"_s}, std::pair{u"Пс 9"_s, u"9–10"_s}, std::pair{u"Пс 113"_s, u"114–115"_s}, std::pair{u"Псалом 146"_s, u"147:1–11"_s}, std::pair{u"Пс 90"_s, u"91"_s}}) QCOMPARE(here(a, hebrew), b);
        for (const auto &x : {u"Пс 5"_s, u"Пс 150"_s, u"Psalm 23"_s, u"Սաղմոս 23"_s, u"Пс 999"_s, u"Ин 3:16"_s}) QCOMPARE(here(x, hebrew), QString());
        Bible g = FakeBible::psalms({{9, 39}, {22, 6}, {113, 26}, {114, 9}, {115, 10}, {146, 11}, {147, 9}}, u"ru"_s);
        g.books[0].name = u"Псалтирь"_s;
        QCOMPARE(here(u"Psalm 23:1"_s, g), u"22:1"_s);
        QCOMPARE(here(u"Սաղմոս 23"_s, g), u"22"_s);
        QVERIFY(here(u"Псалом 22"_s, g).isEmpty() && here(u"Псалтирь 22"_s, g).isEmpty());
        // A Russian translation with the other numbering keeps its own.
        Bible own = hebrew;
        own.books[0].name = u"Псалмы"_s;
        QCOMPARE(here(u"Псалом 23"_s, own), QString());
    }
};
AMVON_TEST(ArmenianTests)

class BibleSearchTests : public QObject {
    Q_OBJECT
private slots:
    void findsWords()
    {
        const BibleSearch s(FakeBible::one({u"Ёлка и река, тихая вода."_s, u"Реки текут к морю"_s, u"Дальняя прорека"_s, u"Garden’s café — quiet water"_s, u"Այգին և գետը։ Խաղա՛ղ օր"_s}));
        auto find = [&](const QString &q) { QList<int> l; for (const auto &h : s.search(q).hits) l.append(h.address.verse); return l; };
        QCOMPARE(find(u"рек"_s), QList<int>({1, 2}));
        QCOMPARE(find(u"ЕЛКА вода"_s), QList<int>{1});
        QCOMPARE(find(u"\"тихая вода\""_s), QList<int>{1});
        QCOMPARE(find(u"\"вода тихая\""_s), QList<int>());
        QCOMPARE(find(u"cafe"_s), QList<int>{4});
        QCOMPARE(find(u"gardens"_s), QList<int>{4});
        QCOMPARE(find(u"եւ գետը"_s), QList<int>{5});
        QCOMPARE(find(u"խաղաղ"_s), QList<int>{5});
        QCOMPARE(find({}), QList<int>());
        QCOMPARE(find(u"море река"_s), QList<int>());
        QCOMPARE(BibleSearch(FakeBible::john()).search(u"river"_s, {}, 5).hits.size(), 5);
        QCOMPARE(BibleSearch(FakeBible::john()).search(u"river"_s, {}, 5).total, 21);
    }
    /// A whole Bible of made-up words: an answer has to come between two letters somebody types.
    void isFastInAWholeBible()
    {
        const QStringList syllables = u"ռա մի նո կե սու վա լի տո բե հու"_s.split(u' ');
        Bible b;
        quint32 n = 7;
        auto next = [&] { n = n * 1103515245u + 12345u; return n >> 16; };
        for (int i = 0; i < 66; ++i) {
            Bible::Book x{BibleBook::all()[i].code, BibleBook::all()[i].armenian[0], {}};
            for (int c = 0; c < 18; ++c) { Bible::Chapter ch; for (int v = 1; v <= 26; ++v) { QStringList w; for (int k = 0; k < 22; ++k) { QString s; for (quint32 y = 1 + next() % 4; y > 0; --y) s += syllables[next() % 10]; w.append(s); } ch.append({v, w.join(u' ')}); } x.chapters.append(ch); }
            b.books.append(x);
        }
        QElapsedTimer t;
        t.start();
        const BibleSearch s(b);
        const auto made = t.restart();
        for (int i = 0; i < 10; ++i) s.search(u"ռամի նոկե"_s);
        const double plain = double(t.nsecsElapsed()) / 1e7;
        s.search(u"rami"_s);
        t.restart();
        for (int i = 0; i < 10; ++i) s.search(u"rami noke"_s);
        const double latin = double(t.nsecsElapsed()) / 1e7;
        qInfo("%d verses: index %lld ms, a search %.1f ms, in Latin letters %.1f ms", b.verseCount(), made, plain, latin);
        QVERIFY(plain < 150 && latin < 300);
    }
};
AMVON_TEST(BibleSearchTests)

#include "BibleTests.moc"
