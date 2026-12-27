#include "Interchange/Bible/BibleFiles.h"
#include "Interchange/Bible/BibleSite.h"
#include "Support.h"
#include <QMutex>
#include <QUrlQuery>

using namespace Qt::StringLiterals;
using namespace amvon;
using namespace amvon::tests;
using Kind = Failure::Kind;
using V = Bible::Verse;
using C = Bible::Chapter;

#define FAILS(what, kind_, name_) do { const auto f_ = failure([&] { what; }); QVERIFY2(f_, "nothing was wrong"); QVERIFY2(f_->kind == kind_, qPrintable(f_->text())); QCOMPARE(f_->name, name_); } while (false)

static QStringList codes(const Bible &b) { QStringList l; for (const auto &x : b.books) l.append(x.code); return l; }

class BibleFileTests : public QObject {
    Q_OBJECT
    static Bible read(const QString &p) { return biblefile::read(p); }
private slots:
    void usfm()
    {
        const Scratch s;
        const QString t = uR"(\id JHN - Garden Text
\h John
\toc2 John
\mt1 The Book of John
\c 3
\s1 A heading
\p
\v 1 The \w river|strong="G1"\w* was \add very\add* wide\f + \ft A note.\f*,
\q1 and \wj deep\wj*.
\v 2-3 Two\x - \xo 1:1 \xt Gen 1.1\x* together.
\p
\v 4 Fourth~verse\zaln-s |x="1"\* here\zaln-e\*.
\c 4
\v 1 Next chapter)"_s;
        const Bible b = read(s.write(u"43-JHN.usfm"_s, t));
        QCOMPARE(b.name, u"Garden Text"_s);
        QCOMPARE(codes(b), QStringList{u"JHN"_s});
        QCOMPARE(b.books[0].name, u"John"_s);
        QCOMPARE(b.books[0].chapter(3), C({V(1, u"The river was very wide, and deep."_s), V(2, u"Two together."_s, 3), V(4, u"Fourth verse here."_s)}));
        QCOMPARE(b.books[0].chapter(4), C({V(1, u"Next chapter"_s)}));
        // One file per book, in a folder and in an archive.
        s.write(u"many/01GEN.sfm"_s, u"\\id GEN\n\\c 1\n\\v 1 Начало сада");
        s.write(u"many/43JHN.sfm"_s, t);
        s.write(u"many/readme.md"_s, u"x");
        const Bible folder = read(s(u"many"_s));
        QCOMPARE(codes(folder), QStringList({u"GEN"_s, u"JHN"_s}));
        QCOMPARE(folder.language, u"ru"_s);
        QCOMPARE(folder.books[0].name, u"Бытие"_s);
        QCOMPARE(read(zipped(s, {{u"a/01GEN.sfm"_s, "\\id GEN\n\\c 1\n\\v 1 Garden"}, {u"a/43JHN.sfm"_s, t.toUtf8()}}, u"b.zip"_s)).books.size(), 2);
        // Lines ending as Windows writes them, and an old code page.
        QCOMPARE(read(s.write(u"crlf.usfm"_s, QString(t).replace(u"\n"_s, u"\r\n"_s))).books, b.books);
        QCOMPARE(read(s.write(u"old.usfm"_s, QByteArray("\\id GEN\n\\c 1\n\\v 1 \xD1\xE0\xE4 \xE1\xFB\xEB \xF2\xE8\xF5"))).books[0].chapter(1), C({V(1, u"Сад был тих"_s)}));
    }
    void osis()
    {
        const Scratch s;
        const QByteArray head = R"(<?xml version="1.0"?><osis xmlns="http://www.bibletechnologies.net/2003/OSIS/namespace"><osisText osisIDWork="GT" xml:lang="en"><header><work osisWork="GT"><title>Garden Text</title><language>en</language></work></header>)";
        const Bible a = read(s.write(u"a.xml"_s, head + R"(<div type="book" osisID="Gen"><chapter osisID="Gen.1"><title>Heading</title><verse osisID="Gen.1.1">The garden <note>n</note>was <hi>quiet</hi>.</verse><verse osisID="Gen.1.2 Gen.1.3">A river.</verse></chapter></div></osisText></osis>)"));
        QCOMPARE(a.name, u"Garden Text"_s);
        QCOMPARE(a.abbreviation, u"GT"_s);
        QCOMPARE(a.language, u"en"_s);
        QCOMPARE(a.books, QList<Bible::Book>({{u"GEN"_s, u"Genesis"_s, {{V(1, u"The garden was quiet."_s), V(2, u"A river."_s, 3)}}}}));
        const Bible b = read(s.write(u"b.osis"_s, head + R"(<div type="book" osisID="John"><chapter sID="John.3" osisID="John.3"/><p><verse sID="John.3.1" osisID="John.3.1"/>First<lb/>line<verse eID="John.3.1"/> <verse sID="John.3.2" osisID="John.3.2"/>second</p><p>goes on<verse eID="John.3.2"/></p><chapter eID="John.3"/></div></osisText></osis>)"));
        QCOMPARE(b.books[0].chapter(3), C({V(1, u"First line"_s), V(2, u"second goes on"_s)}));
    }
    void zefaniaAndOthers()
    {
        const Scratch s;
        const Bible z = read(s.write(u"z.xml"_s, uR"(<?xml version="1.0"?><XMLBIBLE biblename="Other"><INFORMATION><title>Текст сада</title><identifier>TS</identifier><language>RUS</language></INFORMATION><BIBLEBOOK bnumber="1" bname="Бытие" bsname="Быт"><CHAPTER cnumber="1"><CAPTION>Заголовок</CAPTION><VERS vnumber="1">Сад <STYLE css="x">был</STYLE> тих<NOTE>прим.</NOTE>.</VERS><VERS vnumber="2">Река<BR/>текла.</VERS></CHAPTER></BIBLEBOOK><BIBLEBOOK bnumber="45" bname="Иакова"><CHAPTER cnumber="1"><VERS vnumber="1">Письмо</VERS></CHAPTER></BIBLEBOOK></XMLBIBLE>)"));
        QCOMPARE(z.name, u"Текст сада"_s);
        QCOMPARE(z.abbreviation, u"TS"_s);
        QCOMPARE(codes(z), QStringList({u"GEN"_s, u"JAS"_s}));
        QCOMPARE(z.books[0].chapter(1), C({V(1, u"Сад был тих."_s), V(2, u"Река текла."_s)}));
        const Bible p = read(s.write(u"p.spb"_s, u"##spDataVersion:\t1\n##Title:\tՏեքստ\n##Abbreviation:\tՏ\n1\tԾննդոց\t50\n43\tՀովհաննես\t21\n-----\nB001C001V001\t1\t1\t1\t Այգին խաղաղ էր։\nB043C003V016\t43\t3\t16\t Գետը հոսում էր։\n"));
        QCOMPARE(p.name, u"Տեքստ"_s);
        QCOMPARE(p.language, u"hy"_s);
        QCOMPARE(codes(p), QStringList({u"GEN"_s, u"JHN"_s}));
        QCOMPARE(p.books[1].name, u"Հովհաննես"_s);
        QCOMPARE(p.books[1].chapter(3), C({V(16, u"Գետը հոսում էր։"_s)}));
        const Bible x = read(s.write(u"x.xml"_s, QByteArray(R"(<bible translation="Simple"><testament name="Old"><book number="1"><chapter number="1"><verse number="1">Garden</verse></chapter></book></testament></bible>)")));
        QCOMPARE(x.name, u"Simple"_s);
        QCOMPARE(x.books, QList<Bible::Book>({{u"GEN"_s, u"Genesis"_s, {{V(1, u"Garden"_s)}}}}));
    }
    void damagedAndHostile()
    {
        const Scratch s;
        FAILS(read(s.write(u"a.txt"_s, u"just a letter")), Kind::BibleUnknown, u"a.txt"_s);
        FAILS(read(s.write(u"b.xml"_s, u"<XMLBIBLE biblename=\"x\"></XMLBIBLE>")), Kind::BibleEmpty, u"b.xml"_s);
        QVERIFY(failure([&] { read(s.write(u"c.xml"_s, u"<XMLBIBLE><BIBLEBOOK bnumber=\"1\"><CHAPTER cnumber=\"1\"><VERS vnumber=\"1\">cut")); })->kind == Kind::XmlDamaged);
        QVERIFY(failure([&] { read(s.write(u"d.xml"_s, u"<!DOCTYPE x [<!ENTITY a \"b\">]><XMLBIBLE>&a;</XMLBIBLE>")); })->kind == Kind::XmlEntities);
        FAILS(read(zipped(s, {{u"x.pdf"_s, {}}}, u"e.zip"_s)), Kind::BibleUnknown, u"e.zip"_s);
        QVERIFY(failure([&] { read(s(u"absent.xml"_s)); }));
        const Bible odd = read(s.write(u"f.usfm"_s, u"\\id GEN\n\\c 1\n\\v 1 fine \\f + never closed\n\\v 2 also\n\\c 999999\n\\v 1 no\n\\c 1\n\\v x bad\n\\v 5000 no\n\\"));
        QCOMPARE(odd.books[0].chapters.size(), 1);
        QCOMPARE(odd.books[0].chapter(1).size(), 2);
    }
    /// Cut anywhere and with any byte changed, a file either opens or says what is wrong.
    void neverCrashes()
    {
        const Scratch s;
        const ZipReader modules(data(u"modules.zip"_s));
        QList<std::pair<QString, QByteArray>> all{
            {u"x.usfm"_s, "\\id JHN x\n\\h John\n\\c 3\n\\v 1 The \\w river|a=\"b\"\\w* \\f + \\ft n\\f*.\n\\v 2-3 Two."},
            {u"x.xml"_s, "<XMLBIBLE biblename=\"O\"><BIBLEBOOK bnumber=\"1\" bname=\"B\"><CHAPTER cnumber=\"1\"><VERS vnumber=\"1\">One &amp; two</VERS></CHAPTER></BIBLEBOOK></XMLBIBLE>"},
            {u"x.spb"_s, "##Title:\tT\n1\tA\t50\n-----\nB001C001V001\t1\t1\t1\t one\n"},
            {u"x.db3"_s, modules.data(u"wide.db3"_s)}};
        const QString p = s(u"broken/x"_s);
        QDir().mkpath(s(u"broken"_s));
        quint32 n = 11;
        for (const auto &[name, whole] : all) for (int i = 0; i < 250; ++i) {
            QByteArray d = whole;
            n = n * 1103515245u + 12345u;
            const qsizetype at = (n >> 8) % d.size();
            if (i % 5 == 0) d.truncate(at); else for (int k = 0; k <= i % 4; ++k) d[(at + k * 7) % d.size()] = char(n >> (k * 5));
            QFile f(p + name.mid(1));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(d);
            f.close();
            failure([&] { read(f.fileName()); });
        }
    }

    // MARK: Modules
    void moduleFolderFileAndArchive()
    {
        const Scratch s;
        const ZipReader modules(data(u"modules.zip"_s));
        const QByteArray db = modules.data(u"bible.db3"_s);
        const QByteArray meta = "<?xml version=\"1.0\"?><RVBibleMetdata><name>Garden &amp; River</name><abbreviation>ACV</abbreviation><displayAbbreviation>GR</displayAbbreviation><license>Public Domain</license></RVBibleMetdata>";
        s.write(u"Mine/bible.db3"_s, db);
        s.write(u"Mine/rvmetadata.xml"_s, meta);
        const Bible b = read(s(u"Mine/bible.db3"_s));
        QCOMPARE(b.name, u"Garden & River"_s);
        QCOMPARE(b.abbreviation, u"GR"_s);
        QCOMPARE(b.books, QList<Bible::Book>({{u"LUK"_s, u"Garden"_s, {{V(1, u"The gate is open."_s), V(2, u"A bird sings."_s)}, {V(1, u"Rain fell"_s)}}}, {u"PHP"_s, u"Philippians"_s, {{V(1, u"It's \"warm\""_s)}}}}));
        QCOMPARE(read(s(u"Mine"_s)), b);
        QCOMPARE(content(s(u"Mine/bible.db3"_s)), db);
        QCOMPARE(s.files(u"Mine"_s), QStringList({u"bible.db3"_s, u"rvmetadata.xml"_s}));
        QCOMPARE(read(zipped(s, {{u"Text/README.txt"_s, "x"}, {u"Text/bible.db3"_s, db}, {u"Text/rvmetadata.xml"_s, meta}}, u"module.zip"_s)), b);
        // Without its description the module is called like its folder.
        QCOMPARE(read(s.write(u"Other text/bible.db3"_s, db)).name, u"Other text"_s);
        const Bible z = read(s.write(u"z.db3"_s, modules.data(u"z.db3"_s)));
        QCOMPARE(z.name, u"z"_s);
        QCOMPARE(z.books, QList<Bible::Book>({{u"GEN"_s, u"First"_s, {{V(1, u"One"_s), V(2, u"Two"_s)}}}}));
        // Small pages, words over many of them, another encoding, a row that was deleted.
        const Bible w = read(s.write(u"wide.db3"_s, modules.data(u"wide.db3"_s)));
        QCOMPARE(w.books[0].name, u"Սկիզբ"_s);
        QCOMPARE(w.books[0].chapter(1).size(), 2);
        QCOMPARE(w.books[0].chapter(1)[0].text, u"Այգին "_s.repeated(400).trimmed());
        QCOMPARE(w.books[0].chapter(1)[1], V(3, u"last"_s));
    }
    void moduleDamagedAndHostile()
    {
        const Scratch s;
        const ZipReader modules(data(u"modules.zip"_s));
        auto put = [&](const QString &n) { return s.write(n + u".db3"_s, modules.data(n + u".db3"_s)); };
        for (const auto &n : {u"orphans"_s, u"verse"_s, u"book"_s, u"types"_s, u"blob"_s, u"twice"_s, u"negative"_s, u"long"_s}) FAILS(read(put(n)), Kind::ModuleDamaged, n);
        // A view in the place of a table is not read, whatever it would do.
        FAILS(read(put(u"view"_s)), Kind::BibleUnknown, u"view"_s);
        QVERIFY(failure([&] { if (read(put(u"empty"_s)).verseCount() == 0) throw Failure(Kind::BibleEmpty); }));
        QByteArray noise(4096, 0);
        for (int i = 0; i < noise.size(); ++i) noise[i] = char(i * 37);
        FAILS(read(s.write(u"locked.db3"_s, noise)), Kind::ModuleLocked, u"locked"_s);
        QByteArray cut = modules.data(u"whole.db3"_s);
        QCOMPARE(read(put(u"whole"_s)).verseCount(), 250);
        for (qsizetype i = 8192; i < cut.size() - 4096; ++i) cut[i] = 0x5A;
        FAILS(read(s.write(u"cut.db3"_s, cut)), Kind::ModuleDamaged, u"cut"_s);
        s.write(u"Two/a.db3"_s, modules.data(u"bible.db3"_s));
        s.write(u"Two/b.db3"_s, modules.data(u"bible.db3"_s));
        FAILS(read(s(u"Two"_s)), Kind::ModuleSeveral, u"Two"_s);
    }
};
AMVON_TEST(BibleFileTests)

class BibleSiteTests : public QObject {
    Q_OBJECT
    static SiteText fetch(const FakeSite &f, const QString &address = u"garden.example"_s) { return BibleSite(address, f.get()).fetch(); }
private slots:
    void publishedText()
    {
        const SiteText t = fetch(FakeSite());
        QCOMPARE(t.bible, t.published);
        QCOMPARE(t.ignored, 0);
        QCOMPARE(t.bible.name, u"Garden Text"_s);
        QCOMPARE(t.bible.books.size(), 66);
        QCOMPARE(t.bible.verseCount(), 65 * 2 + 5);
        QCOMPARE(t.bible.books[18].code, u"PSA"_s);
        QCOMPARE(t.bible.books[18].name, u"Book 19"_s);
        QCOMPARE(t.bible.books[18].chapter(2)[2], V(3, u"Book 19 chapter 2 line 3"_s));
    }
    void corrections()
    {
        FakeSite f;
        f.correct({FakeSite::record(u"19_2"_s, QStringList{u"New  first"_s, u"Book 19 chapter 2 line 2"_s, u"Book 19 chapter 2 line 3"_s}), FakeSite::record(u"1_1"_s, {})}, {}, u"a+b/c="_s);
        f.correct({FakeSite::record(u"42_1"_s, QStringList{u"Only one"_s}), FakeSite::record(u"42_9"_s, QStringList{u"No such chapter"_s}), FakeSite::record(u"67_1"_s, QStringList{u"x"_s}), FakeSite::record(u"40_1"_s, QStringList{u"ok"_s, u" "_s}), FakeSite::record(u"odd"_s, QStringList{u"x"_s}), FakeSite::record(u"41_1"_s, QStringList{})}, u"#a+b/c="_s);
        f.files[FakeSite::database() + u"meta/site"_s] = "{\"name\":\"x\",\"fields\":{\"bookNames\":{\"mapValue\":{\"fields\":{\"43\":{\"stringValue\":\"Fourth\"},\"99\":{\"stringValue\":\"x\"}}}}}}";
        const SiteText t = fetch(f);
        const BibleChanges c(t.published, t.bible);
        QCOMPARE(t.ignored, 6);
        QCOMPARE(c.names.size(), 1);
        QCOMPARE(c.names[0].after, std::optional(u"Fourth"_s));
        QCOMPARE(c.chapters(), 2);
        using X = BibleChanges::Change;
        QCOMPARE(c.verses, QList<X>({{u"PSA"_s, 2, 1, u"Book 19 2:1"_s, u"Book 19 chapter 2 line 1"_s, u"New first"_s}, {u"LUK"_s, 1, 1, u"Book 42 1:1"_s, u"Book 42 chapter 1 line 1"_s, u"Only one"_s}, {u"LUK"_s, 1, 2, u"Book 42 1:2"_s, u"Book 42 chapter 1 line 2"_s, std::nullopt}}));
    }
    void incompleteOrOdd()
    {
        auto fails = [](Kind k, const std::function<void(FakeSite &)> &change) { FakeSite f; change(f); const auto e = failure([&] { fetch(f); }); return e && e->kind == k; };
        const QString a = u"garden.example/"_s, thirty = a + u"data/json/b30.json"_s, index = a + u"data/index.js"_s, chapters = FakeSite::database() + u"chapters"_s;
        QVERIFY(fails(Kind::SiteNotABible, [&](auto &f) { f.files.remove(index); }));
        QVERIFY(fails(Kind::SiteNotABible, [&](auto &f) { f.files[index] = "AB.index={\"books\":["; }));
        QVERIFY(fails(Kind::SiteNotABible, [&](auto &f) { f.files[index] = "AB.index=load();{}"; }));
        QVERIFY(fails(Kind::SiteIncomplete, [&](auto &f) { f.files[index] = "AB.index={\"books\":[{\"i\":1,\"vs\":[2]}]};"; }));
        QVERIFY(fails(Kind::SiteIncomplete, [&](auto &f) { f.files.remove(thirty); }));
        for (const auto &d : {"[[\"one\"]]", "[[\"one\",\"  \"]]", "[[\"one\",\"two\"],[\"x\"]]", "<html>"}) QVERIFY2(fails(Kind::SiteIncomplete, [&](auto &f) { f.files[thirty] = d; }), d);
        QVERIFY(fails(Kind::SiteIncomplete, [&](auto &f) { f.files.remove(chapters); }));
        QVERIFY(fails(Kind::SiteIncomplete, [&](auto &f) { f.files[chapters] = "<html>"; }));
        QVERIFY(fails(Kind::SiteTooLarge, [&](auto &f) { f.files[thirty] = QByteArray(6 << 20, 0); }));
        QVERIFY(fails(Kind::SiteTooLarge, [&](auto &f) { f.correct({}, {}, u"x"_s); f.correct({}, u"#x"_s, u"x"_s); }));
    }
    void stopped()
    {
        StopSign sign;
        sign.stop();
        bool was = false;
        try { BibleSite(u"garden.example"_s, FakeSite().get()).fetch({}, sign); } catch (const Stopped &) { was = true; }
        QVERIFY(was);
    }
    void addresses()
    {
        QCOMPARE(BibleSite(u" bible-propresenter.vercel.app "_s).address.toString(), BibleSite::home() + u'/');
        QCOMPARE(BibleSite(u"https://a.example/bible/index.html?x=1#y"_s).address.toString(), u"https://a.example/bible/"_s);
        for (const auto &x : {u"http://a.example"_s, u"ftp://a.example"_s}) QVERIFY(failure([&] { BibleSite b(x); })->kind == Kind::SiteNotSecure);
        for (const auto &x : {u""_s, u"hello"_s, u"file:///etc/hosts.x"_s, u"https://me:secret@a.example"_s}) QVERIFY2(failure([&] { BibleSite b(x); })->kind == Kind::SiteAddress, qPrintable(x));
        QCOMPARE(BibleSite::project(u"firebase: null"_s), QString());
        QCOMPARE(BibleSite::project(u"projectId: 'loose-one'"_s), QString());
        const WordDifference d(u"the old gate is open"_s, u"the new gate is open"_s);
        QCOMPARE(d.before, WordDifference::Parts({u"the "_s, u"old "_s, u"gate is open"_s}));
        QCOMPARE(d.after, WordDifference::Parts({u"the "_s, u"new "_s, u"gate is open"_s}));
        QCOMPARE(WordDifference(u"one"_s, u"one two"_s).after, WordDifference::Parts({u"one "_s, u"two"_s, {}}));
    }
};
AMVON_TEST(BibleSiteTests)
#include "BibleSourceTests.moc"
