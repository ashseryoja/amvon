#include "Golden.h"
#include "Tests.h"
#include <QDir>

using namespace amvon;
using namespace amvon::tests;

namespace {
QJsonObject expected(const QString &path, bool isForeign)
{
    auto o = normal(QJsonDocument::fromJson(file(path)).object());
    if (!isForeign) return o;
    // Colours of Windows are taken as they are, and the edge of a page means nothing on a slide.
    QJsonArray runs;
    for (const auto &v : o["runs"].toArray()) {
        auto r = v.toObject();
        auto p = r["paragraph"].toObject();
        p.remove("tail");
        if (r["color"].toArray() != QJsonArray{0, 0, 0, 1}) r.remove("color");
        r["paragraph"] = p;
        runs.append(r);
    }
    o["runs"] = joined(runs);
    return o;
}
}

class RtfTests : public QObject {
    Q_OBJECT
    static QByteArray rtf(const QByteArray &body, const QByteArray &head = {}) { return "{\\rtf1\\ansi" + head + "{\\fonttbl{\\f0 Arial;}}" + body + "}"; }
    /// Text without paragraph settings gets those of new text on the Mac, and the colour of a line that is not there, or is that of the letters, says nothing.
    static void meaning(TextStyle &s)
    {
        auto &p = s.paragraph;
        auto &c = s.character;
        if (p.alignment == ProElement::Alignment::Natural) p.alignment = ProElement::Alignment::Left;
        if (p.tailIndent < 0) p.tailIndent += 432;
        if (!c.underline || c.underlineColor == c.color) c.underlineColor.reset();
        if (!c.strike || c.strikeColor == c.color) c.strikeColor.reset();
        if (c.strokeWidth == 0 || c.strokeColor == c.color) c.strokeColor.reset();
    }
private slots:
    void readsWhatTheMacReads_data()
    {
        QTest::addColumn<QString>("path");
        const QDir d(tests::data("golden/rtf"));
        for (const auto &f : d.entryList({"*.rtf"})) QTest::newRow(qPrintable(f)) << d.filePath(f);
    }
    void readsWhatTheMacReads()
    {
        QFETCH(QString, path);
        const bool isForeign = !file(path).left(400).contains("cocoartf");
        const auto e = expected(path.chopped(4) + ".json", isForeign);
        auto a = dump(RichText::parse(file(path)));
        if (isForeign) { QJsonArray runs; const auto want = e["runs"].toArray(); int n = 0; for (const auto &v : a["runs"].toArray()) { auto r = v.toObject(); if (!want[n++].toObject().contains("color")) r.remove("color"); auto p = r["paragraph"].toObject(); p.remove("tail"); r["paragraph"] = p; runs.append(r); } a["runs"] = joined(runs); }
        QCOMPARE(a["text"].toString(), e["text"].toString());
        QCOMPARE(difference(a, e), QString());
    }
    void writesWhatItReads_data() { readsWhatTheMacReads_data(); }
    void writesWhatItReads()
    {
        QFETCH(QString, path);
        const auto t = RichText::parse(file(path));
        auto again = RichText::parse(t.rtf());
        QCOMPARE(again.text, t.text);
        auto a = t;
        for (auto *x : {&a, &again}) x->apply(0, x->length(), meaning);
        QCOMPARE(difference(dump(again), dump(a)), QString());
    }
    /// Does the Mac read what this program writes like what it was made of? By hand, on a Mac:
    /// AMVON_WRITTEN=<folder> scripts/w test RtfTests, then mac/run read <folder>/*.rtf, then the first again.
    void theMacReadsOurs()
    {
        const QDir from(tests::data("golden/rtf")), to(qEnvironmentVariable("AMVON_WRITTEN"));
        if (!qEnvironmentVariableIsSet("AMVON_WRITTEN")) return;
        for (const auto &f : from.entryList({"*.rtf"})) {
            auto t = RichText::parse(file(from.filePath(f)));
            const auto read = QJsonDocument::fromJson(file(to.filePath(f.chopped(4) + ".json"))).object();
            QFile o(to.filePath(f));
            QVERIFY(o.open(QIODevice::WriteOnly));
            o.write(t.rtf());
            if (read.isEmpty()) continue;
            t.apply(0, t.length(), meaning);
            auto r = read["runs"].toArray();
            for (int n = 0; n < r.size(); ++n) { auto v = r[n].toObject(); const auto c = v["color"]; for (const auto &[line, tint] : {std::pair("underline", "underlineColor"), std::pair("strike", "strikeColor"), std::pair("stroke", "strokeColor")}) if (!v.contains(QLatin1String(line)) || v[QLatin1String(tint)] == c) v.remove(QLatin1String(tint)); r[n] = v; }
            if (const auto d = difference(normal({{"text", read["text"]}, {"runs", r}}), dump(t)); !d.isEmpty()) qWarning("%s", qPrintable(f + u' ' + d));
            QCOMPARE(read["text"].toString(), t.text);
        }
    }
    void colours()
    {
        // Word means the colours of the screen; old Mac files another space.
        QCOMPARE(RichText::parse(rtf("\\cf1 a", "{\\colortbl;\\red255\\green0\\blue0;}")).runs[0].style.character.color, ProColor(1, 0, 0));
        QVERIFY(RichText::parse(rtf("\\cf1 a", "\\cocoartf1504{\\colortbl;\\red255\\green0\\blue0;}")).runs[0].style.character.color.g > 0.1);
    }
    void codePages()
    {
        const auto one = [](const char *charset, const char *bytes) { return RichText::parse(QByteArray("{\\rtf1\\ansi\\ansicpg1252{\\fonttbl{\\f0\\fcharset") + charset + " Arial;}}\\f0 " + bytes + "}").text; };
        QCOMPARE(one("204", "\\'cf\\'f0\\'e8"), QStringLiteral("При"));
        QCOMPARE(one("238", "\\'9e\\'e8"), QStringLiteral("žč"));
        QCOMPARE(one("161", "\\'e1\\'e2"), QStringLiteral("αβ"));
        QCOMPARE(one("0", "\\'93q\\'94 \\'97 \\'80"), QStringLiteral("“q” — €"));
        QCOMPARE(one("128", "\\'82\\'a0"), QStringLiteral("あ"));
        QCOMPARE(one("77", "\\'8e"), QStringLiteral("é"));
        QCOMPARE(RichText::parse(rtf("\\'cf\\'f0\\'e8", "\\ansicpg1251")).text, QStringLiteral("При"));
    }
    void unicode()
    {
        QCOMPARE(RichText::parse(rtf("\\uc1\\u1055?\\u1088\\'d0\\uc0\\u1080 x\\uc2\\u233??y\\uc1\\u-10179?\\u-8704?")).text, QStringLiteral("Приxéy😀"));
        QCOMPARE(RichText::parse(rtf("a{\\upr{old}{\\*\\ud{new}}}b")).text, QStringLiteral("anewb"));
    }
    void onlyTheTextCounts()
    {
        const auto t = RichText::parse("{\\rtf1\\ansi{\\fonttbl{\\f0 Arial;}}{\\stylesheet{\\s0 Normal;}}{\\info{\\title t}}{\\*\\generator Word;}\\pard a{\\pict\\pngblip 8950}{\\*\\unknown{x}y}\\bin3 {{{b{\\field{\\*\\fldinst{HYPERLINK \"x\"}}{\\fldrslt link}}{\\footnote n}\\par}");
        QCOMPARE(t.text, QStringLiteral("ablink\n"));
        QVERIFY(RichText::parse("no rtf").isEmpty());
        QVERIFY(RichText::parse("{\\rtf1").isEmpty());
        QCOMPARE(RichText::parse("{\\rtf1 a\\'4").text, QStringLiteral("a"));
    }
    void listsOfOtherPrograms()
    {
        const QByteArray head = "{\\*\\listtable{\\list{\\listlevel\\levelnfc1\\levelstartat2{\\leveltext\\'03(\\'00);}{\\levelnumbers\\'02;}}\\listid7}{\\list{\\listlevel\\levelnfc23{\\leveltext\\'01\\u-3929 ?;}}\\listid8}}{\\*\\listoverridetable{\\listoverride\\listid7\\ls1}{\\listoverride\\listid8\\ls2}}";
        const auto t = RichText::parse(rtf("\\pard{\\listtext(II)\\tab}\\ls1\\ilvl0 a\\par\\pard\\ls2 b\\par\\pard c", head));
        QCOMPARE(t.text, QStringLiteral("a\nb\nc"));
        QCOMPARE(*t.styleAt(0).paragraph.list, (ListStyle{QStringLiteral("({upper-roman})"), 2}));
        QCOMPARE(t.styleAt(2).paragraph.list->format, QStringLiteral("{square}"));
        QVERIFY(!t.styleAt(4).paragraph.list);
        // WordPad
        const auto w = RichText::parse(rtf("\\pard{\\pntext\\f0\\'B7\\tab}{\\*\\pn\\pnlvlblt\\pnf0\\pnindent0{\\pntxtb\\'B7}}\\fi-360\\li720 a\\par{\\pntext\\f0\\'B7\\tab}b\\par\\pard{\\*\\pn\\pnlvlbody\\pnstart3\\pndec{\\pntxta.}}c\\par\\pard d"));
        QCOMPARE(w.text, QStringLiteral("a\nb\nc\nd"));
        QVERIFY(w.styleAt(0).paragraph.list && w.styleAt(2).paragraph.list && !w.styleAt(6).paragraph.list);
        QCOMPARE(*w.styleAt(4).paragraph.list, (ListStyle{QStringLiteral("{decimal}."), 3}));
    }
    void fontNamesSurvive()
    {
        // A name nobody knows here comes back as it was, whatever draws it.
        const auto t = RichText::parse("{\\rtf1\\ansi\\cocoartf2822{\\fonttbl\\f0\\fnil Nobody-Medium;\\f1\\fnil HelveticaNeue-Bold;}\\f0 a\\f1\\b b}");
        QCOMPARE(t.runs[0].style.character.font, QStringLiteral("Nobody-Medium"));
        QCOMPARE(t.runs[1].style.character.font, QStringLiteral("HelveticaNeue-Bold"));
        QVERIFY(t.rtf().contains(" Nobody-Medium;") && t.rtf().contains(" HelveticaNeue-Bold;"));
    }
};
AMVON_TEST(RtfTests)
#include "RtfTests.moc"
