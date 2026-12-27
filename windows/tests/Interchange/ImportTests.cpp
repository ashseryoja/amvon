#include "Interchange/Files/Documents.h"
#include "Interchange/Files/PowerPoint.h"
#include "Interchange/Lyrics.h"
#include "Interchange/Media/MediaLink.h"
#include "Render/RichText.h"
#include "Support.h"
#include <QtEndian>

using namespace amvon;
using namespace amvon::tests;
using namespace Qt::StringLiterals;
using Kind = Failure::Kind;

/// A small PowerPoint file with neutral content.
namespace deck {
static const QByteArray ns = "xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\" xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\" xmlns:p=\"http://schemas.openxmlformats.org/presentationml/2006/main\"";
struct Rel { QByteArray id, type, target; };
static QByteArray rels(const QList<Rel> &l)
{
    QByteArray d = "<?xml version=\"1.0\"?><Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">";
    for (const auto &r : l) d += "<Relationship Id=\"" + r.id + "\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/" + r.type + "\" Target=\"" + r.target + "\"/>";
    return d + "</Relationships>";
}
static QByteArray xml(const QByteArray &tag, const QByteArray &body, const QByteArray &attributes = {}) { return "<?xml version=\"1.0\" encoding=\"UTF-8\"?><p:" + tag + ' ' + ns + ' ' + attributes + '>' + body + "</p:" + tag + '>'; }
static QByteArray place(int x, int y, int w, int h) { return "<a:off x=\"" + QByteArray::number(x) + "\" y=\"" + QByteArray::number(y) + "\"/><a:ext cx=\"" + QByteArray::number(w) + "\" cy=\"" + QByteArray::number(h) + "\"/>"; }
struct Look { QByteArray ph, props, geometry = "rect"; };
static QByteArray box(const QByteArray &name, int x, int y, int w, int h, const QByteArray &text, const Look &l = {})
{
    return "<p:sp><p:nvSpPr><p:cNvPr id=\"2\" name=\"" + name + "\"/><p:cNvSpPr/><p:nvPr>" + l.ph + "</p:nvPr></p:nvSpPr><p:spPr>" + (w > 0 ? "<a:xfrm>" + place(x, y, w, h) + "</a:xfrm>" : QByteArray()) + "<a:prstGeom prst=\"" + l.geometry + "\"/>" + l.props + "</p:spPr>" + (text.isEmpty() ? QByteArray() : "<p:txBody><a:bodyPr/>" + text + "</p:txBody>") + "</p:sp>";
}
static QByteArray par(const QByteArray &t, const QByteArray &run = ">") { return "<a:p><a:r><a:rPr " + run + "</a:rPr><a:t>" + t + "</a:t></a:r></a:p>"; }
static QString write(const Scratch &s, const QString &name = u"Talk.pptx"_s, const std::function<void(Files &)> &change = {})
{
    const QByteArray theme = "<?xml version=\"1.0\"?><a:theme " + ns + "><a:themeElements><a:clrScheme name=\"x\"><a:dk1><a:sysClr val=\"windowText\" lastClr=\"111111\"/></a:dk1><a:lt1><a:srgbClr val=\"FFFFFF\"/></a:lt1><a:accent1><a:srgbClr val=\"336699\"/></a:accent1></a:clrScheme><a:fontScheme name=\"x\"><a:majorFont><a:latin typeface=\"Georgia\"/></a:majorFont><a:minorFont><a:latin typeface=\"Arial\"/></a:minorFont></a:fontScheme></a:themeElements></a:theme>";
    const QByteArray title = par("Quarterly walk", "b=\"1\">") + "<a:p><a:r><a:t>in the park</a:t></a:r></a:p>";
    const QByteArray red = "<a:solidFill><a:srgbClr val=\"FF0000\"/></a:solidFill>";
    const QByteArray group = "<p:grpSp><p:nvGrpSpPr><p:cNvPr id=\"9\" name=\"G\"/></p:nvGrpSpPr><p:grpSpPr><a:xfrm>" + place(2000000, 1000000, 4000000, 2000000) + "<a:chOff x=\"0\" y=\"0\"/><a:chExt cx=\"2000000\" cy=\"1000000\"/></a:xfrm></p:grpSpPr>" + box("Inner", 1000000, 0, 1000000, 500000, "", {"", red, "ellipse"}) + "</p:grpSp>";
    const QByteArray photo = "<p:pic><p:nvPicPr><p:cNvPr id=\"5\" name=\"Photo\"/><p:cNvPicPr/><p:nvPr/></p:nvPicPr><p:blipFill><a:blip r:embed=\"rId5\"/></p:blipFill><p:spPr><a:xfrm>" + place(6096000, 3429000, 3048000, 1714500) + "</a:xfrm></p:spPr></p:pic>";
    const QByteArray chart = "<p:graphicFrame><p:xfrm>" + place(0, 0, 9, 9) + "</p:xfrm><a:graphic><a:graphicData uri=\"http://schemas.openxmlformats.org/drawingml/2006/chart\"/></a:graphic></p:graphicFrame>";
    const QByteArray water = "<a:p><a:pPr lvl=\"0\"><a:buChar char=\"•\"/></a:pPr><a:r><a:rPr sz=\"2000\"><a:solidFill><a:srgbClr val=\"00FF00\"/></a:solidFill></a:rPr><a:t>Bring water</a:t></a:r></a:p>";
    const QByteArray accent = "<a:solidFill><a:schemeClr val=\"accent1\"/></a:solidFill>";
    Files f{
        {u"ppt/presentation.xml"_s, xml("presentation", "<p:sldIdLst><p:sldId id=\"256\" r:id=\"rId2\"/><p:sldId id=\"257\" r:id=\"rId3\"/></p:sldIdLst><p:sldSz cx=\"12192000\" cy=\"6858000\"/>")},
        {u"ppt/_rels/presentation.xml.rels"_s, rels({{"rId2", "slide", "slides/slide1.xml"}, {"rId3", "slide", "/ppt/slides/slide2.xml"}})},
        {u"ppt/slides/slide1.xml"_s, xml("sld", "<p:cSld><p:spTree>" + box("Title 1", 0, 0, 0, 0, title, {"<p:ph type=\"title\"/>"}) + photo + group + box("Date", 0, 0, 100, 100, par("today"), {"<p:ph type=\"dt\"/>"}) + "</p:spTree></p:cSld>")},
        {u"ppt/slides/_rels/slide1.xml.rels"_s, rels({{"rId1", "slideLayout", "../slideLayouts/slideLayout1.xml"}, {"rId5", "image", "../media/image1.png"}, {"rId6", "notesSlide", "../notesSlides/notesSlide1.xml"}})},
        {u"ppt/slides/slide2.xml"_s, xml("sld", "<p:cSld><p:bg><p:bgPr>" + accent + "</p:bgPr></p:bg><p:spTree>" + box("Body", 1219200, 685800, 6096000, 3429000, water) + chart + "</p:spTree></p:cSld>", "show=\"0\"")},
        {u"ppt/slides/_rels/slide2.xml.rels"_s, rels({{"rId1", "slideLayout", "../slideLayouts/slideLayout1.xml"}})},
        {u"ppt/slideLayouts/slideLayout1.xml"_s, xml("sldLayout", "<p:cSld><p:spTree>" + box("Title", 609600, 342900, 10972800, 1371600, "", {"<p:ph type=\"title\"/>"}) + "</p:spTree></p:cSld>")},
        {u"ppt/slideLayouts/_rels/slideLayout1.xml.rels"_s, rels({{"rId1", "slideMaster", "../slideMasters/slideMaster1.xml"}})},
        {u"ppt/slideMasters/slideMaster1.xml"_s, xml("sldMaster", "<p:cSld><p:bg><p:bgRef idx=\"1001\"><a:schemeClr val=\"bg1\"/></p:bgRef></p:bg><p:spTree>" + box("Bar", 0, 6000000, 12192000, 200000, "", {"", accent}) + "</p:spTree></p:cSld><p:clrMap bg1=\"lt1\" tx1=\"dk1\" bg2=\"lt2\" tx2=\"dk2\" accent1=\"accent1\"/><p:txStyles><p:titleStyle><a:lvl1pPr algn=\"ctr\"><a:defRPr sz=\"4400\"><a:solidFill><a:schemeClr val=\"tx1\"/></a:solidFill><a:latin typeface=\"+mj-lt\"/></a:defRPr></a:lvl1pPr></p:titleStyle></p:txStyles>")},
        {u"ppt/slideMasters/_rels/slideMaster1.xml.rels"_s, rels({{"rId1", "theme", "../theme/theme1.xml"}})},
        {u"ppt/theme/theme1.xml"_s, theme},
        {u"ppt/media/image1.png"_s, png(320, 180)},
        {u"ppt/notesSlides/notesSlide1.xml"_s, xml("notes", "<p:cSld><p:spTree>" + box("Notes", 0, 0, 0, 0, par("Speak slowly"), {"<p:ph type=\"body\" idx=\"1\"/>"}) + "</p:spTree></p:cSld>")}};
    if (change) change(f);
    return zipped(s, f, name);
}
}

/// Pages of 400 × 200 points with the left half in one colour: the first red, others blue.
static QByteArray pdf(int pages)
{
    QList<QByteArray> objects{"<< /Type /Catalog /Pages 2 0 R >>", {}};
    QByteArray kids;
    for (int i = 0; i < pages; ++i) {
        const QByteArray paint = (i == 0 ? "1 0 0 rg" : "0 0 1 rg") + QByteArray(" 0 0 200 200 re f");
        kids += QByteArray::number(objects.size() + 1) + " 0 R ";
        objects.append("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 400 200] /Resources << >> /Contents " + QByteArray::number(objects.size() + 2) + " 0 R >>");
        objects.append("<< /Length " + QByteArray::number(paint.size()) + " >>\nstream\n" + paint + "\nendstream");
    }
    objects[1] = "<< /Type /Pages /Count " + QByteArray::number(pages) + " /Kids [" + kids + "] >>";
    QByteArray d = "%PDF-1.4\n", table;
    for (qsizetype i = 0; i < objects.size(); ++i) { table += QByteArray::number(d.size()).rightJustified(10, '0') + " 00000 n \n"; d += QByteArray::number(i + 1) + " 0 obj\n" + objects[i] + "\nendobj\n"; }
    const QByteArray n = QByteArray::number(objects.size() + 1), at = QByteArray::number(d.size());
    return d + "xref\n0 " + n + "\n0000000000 65535 f \n" + table + "trailer\n<< /Size " + n + " /Root 1 0 R >>\nstartxref\n" + at + "\n%%EOF\n";
}
static ProPresentation again(const ProPresentation &p) { return *ProPresentation::parse(p.encoded()); }

class DocumentTests : public QObject {
    Q_OBJECT
private slots:
    void plainTextAndRtf()
    {
        const Scratch s;
        QCOMPARE(textimport::text(s.write(u"a.txt"_s, QByteArray("\xF1\xF2\xF0\xEE\xEA\xE0\n\n\xE4\xE2\xE5"))), u"строка\n\nдве"_s);
        TextStyle style;
        QCOMPARE(textimport::text(s.write(u"b.rtf"_s, RichText(u"One\nTwo\n\nՏուն"_s, style).rtf())), u"One\nTwo\n\nՏուն"_s);
        QCOMPARE(textimport::text(s.write(u"folder.rtfd/TXT.rtf"_s, RichText(u"Inside"_s, style).rtf()).section(u'/', 0, -2)), u"Inside"_s);
        QCOMPARE(failure([&] { textimport::text(s.write(u"c.txt"_s, u" \n ")); }), Failure(Kind::Empty, u"c.txt"_s));
        QCOMPARE(failure([&] { textimport::text(s.write(u"d.doc"_s, u"x")); }), Failure(Kind::OldOffice, u"d.doc"_s));
        QCOMPARE(failure([&] { textimport::text(s.write(u"e.rtf"_s, u"no rtf")); }), Failure(Kind::Unreadable, u"e.rtf"_s));
        QCOMPARE(failure([&] { textimport::text(s(u"absent.txt"_s)); }), Failure(Kind::Missing, u"absent.txt"_s));
    }
    void wordDocuments()
    {
        const Scratch s;
        auto p = [](const QByteArray &t) { return "<w:p><w:r><w:rPr><w:b/></w:rPr><w:t>" + t + "</w:t></w:r></w:p>"; };
        auto doc = [](const QByteArray &b) { return "<?xml version=\"1.0\"?><w:document xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\"><w:body>" + b + "</w:body></w:document>"; };
        const QByteArray body = p("Verse 1") + "<w:p><w:r><w:t xml:space=\"preserve\">one </w:t></w:r><w:hyperlink><w:r><w:t>two</w:t></w:r></w:hyperlink><w:r><w:br/><w:t>three</w:t></w:r><w:del><w:r><w:delText>gone</w:delText></w:r></w:del></w:p><w:p/>" + p("four") + "<w:tbl><w:tr><w:tc>" + p("cell") + "</w:tc></w:tr></w:tbl><w:sectPr/>";
        const QString t = textimport::text(zipped(s, {{u"[Content_Types].xml"_s, {}}, {u"word/document.xml"_s, doc(body)}}, u"a.docx"_s));
        QCOMPARE(t, u"Verse 1\none two\nthree\n\nfour\ncell\n"_s);
        QCOMPARE(failure([&] { textimport::text(zipped(s, {{u"other"_s, {}}}, u"b.docx"_s)); }), Failure(Kind::Unreadable, u"b.docx"_s));
        QCOMPARE(failure([&] { textimport::text(zipped(s, {{u"word/document.xml"_s, "<w:doc"}}, u"c.docx"_s)); })->kind, Kind::XmlDamaged);
        QCOMPARE(failure([&] { textimport::text(s.write(u"d.docx"_s, u"nonsense")); })->kind, Kind::NotAnArchive);
        const QByteArray evil = content(zipped(s, {{u"aa/bb.xml"_s, {}}, {u"word/document.xml"_s, doc(p("x"))}}, u"f.docx"_s)).replace("aa/bb.xml", "../bb.xml");
        QCOMPARE(failure([&] { textimport::text(s.write(u"e.docx"_s, evil)); }), Failure(Kind::UnsafePath, u"../bb.xml"_s));
    }

    void powerPointKeepsItsLayout()
    {
        const Scratch s;
        const auto r = powerpoint::read(deck::write(s), SlideMode::Layout, DeckBuilder(), s(u"Media"_s));
        const auto p = again(r.presentation);
        QCOMPARE(p.name(), u"Talk"_s);
        QCOMPARE(p.cues.size(), 2);
        QVERIFY(p.cues[0].isEnabled() && !p.cues[1].isEnabled());
        const auto one = *p.cues[0].slide();
        QVERIFY(one.size() == ProSize(1920, 1080) && one.background() == ProColor::white());
        const auto e = one.elements();
        QStringList names;
        for (const auto &x : e) names.append(x.name());
        QCOMPARE(names, (QStringList{u"Bar"_s, u"Title 1"_s, u"Photo"_s, u"Inner"_s})); // the date is left out
        QCOMPARE(plain::text(e[1]), u"Quarterly walk\nin the park"_s);
        QVERIFY(e[1].frame() == ProRect(96, 54, 1728, 216)); // from the layout
        const auto style = RichText::parse(*e[1].rtf()).styleAt(0);
        QCOMPARE(style.character.font, u"Georgia-Bold"_s);
        QVERIFY(std::abs(style.character.size - 88) < 0.5);
        QCOMPARE(style.paragraph.alignment, ProElement::Alignment::Center);
        QVERIFY(e[2].frame() == ProRect(960, 540, 480, 270));
        const QString file = e[2].fillMedia()->url()->toLocalFile();
        QVERIFY(file.startsWith(s(u"Media/Talk/"_s)));
        QCOMPARE(content(file), png(320, 180));
        const auto inner = e[3].frame(); // moved and scaled by its group
        QCOMPARE((QList<int>{qRound(inner.x * 10), qRound(inner.y * 10), qRound(inner.width * 10), qRound(inner.height * 10)}), (QList<int>{6299, 1575, 3150, 1575}));
        QVERIFY(e[3].fillColor() == ProColor(1, 0, 0));
        QCOMPARE(RichText::parse(*one.notesRTF()).text, u"Speak slowly"_s);
        const auto two = *p.cues[1].slide();
        QCOMPARE(two.background().color().rgb(), QColor(0x33, 0x66, 0x99).rgb());
        const auto body = two.elements().last();
        QCOMPARE(plain::text(body), u"• Bring water"_s);
        QVERIFY(body.textColor() == ProColor(0, 1, 0));
        QCOMPARE(r.notes, QStringList{u"1 × chart could not be carried over."_s});
    }
    void powerPointAsText()
    {
        const Scratch s;
        const auto r = powerpoint::read(deck::write(s), SlideMode::Text, DeckBuilder(), s(u"Media"_s));
        QCOMPARE(texts(r.presentation), (QList<QStringList>{{u"Quarterly walk\nin the park"_s}, {u"Bring water"_s}}));
        QVERIFY(!QFileInfo::exists(s(u"Media/Talk"_s)));
    }
    void damagedPowerPoint()
    {
        const Scratch s;
        auto read = [&](const QString &path) { return powerpoint::read(path, SlideMode::Layout, DeckBuilder(), s(u"M"_s)); };
        QCOMPARE(failure([&] { read(s.write(u"a.pptx"_s, u"nonsense")); }), Failure(Kind::Unreadable, u"a.pptx"_s));
        QCOMPARE(failure([&] { read(s.write(u"b.pptx"_s, QByteArray("\xD0\xCF\x11\xE0\1\2\3\4"))); }), Failure(Kind::Locked, u"b.pptx"_s));
        const auto half = read(deck::write(s, u"c.pptx"_s, [](Files &f) { f.removeIf([](const auto &x) { return x.first == u"ppt/slides/slide2.xml" || x.first == u"ppt/media/image1.png"; }); }));
        QCOMPARE(half.presentation.cues.size(), 1);
        QVERIFY(half.notes.contains(u"1 slide could not be read."_s) && half.notes.contains(u"1 × linked picture could not be carried over."_s));
        const auto broken = read(deck::write(s, u"d.pptx"_s, [](Files &f) { for (auto &x : f) if (x.first.endsWith(u".png")) x.second = "no picture"; }));
        QVERIFY(broken.notes.contains(u"1 × damaged picture could not be carried over."_s));
        QCOMPARE(failure([&] { read(deck::write(s, u"e.pptx"_s, [](Files &f) { f.removeIf([](const auto &x) { return x.first.startsWith(u"ppt/slides/"); }); })); }), Failure(Kind::Unreadable, u"e.pptx"_s));
        for (const auto &f : s.files(u"M"_s)) QVERIFY(!f.startsWith(u'.'));
        // Numbers nobody expects.
        read(deck::write(s, u"f.pptx"_s, [](Files &f) { for (auto &x : f) if (x.first.endsWith(u"slide1.xml")) x.second.replace("3048000", "1e999").replace("6096000", "-nan"); }));
    }

    void pdfPagesBecomeSlides()
    {
        const Scratch s;
        const auto p = elsewhere([&] { return pictureimport::pdf(s.write(u"Pages.pdf"_s, pdf(2)), DeckBuilder(), s(u"Media"_s)); });
        QCOMPARE(p.name(), u"Pages"_s);
        QCOMPARE(p.cues.size(), 2);
        const auto e = p.cues[0].slide()->elements().first();
        const QString file = e.fillMedia()->url()->toLocalFile();
        QVERIFY(e.frame() == ProRect(0, 60, 1920, 960));
        QCOMPARE(file, s(u"Media/Pages/Pages 001.png"_s));
        const QImage i(file);
        QCOMPARE(i.size(), QSize(3200, 1600));
        QVERIFY(i.pixelColor(100, 800).red() > 230 && i.pixelColor(100, 800).blue() < 80);
        QCOMPARE(i.pixelColor(3000, 800).rgb(), QColor(Qt::white).rgb());
        auto read = [&](const QString &path, const StopSign &sign = {}) { return failure([&] { elsewhere([&] { return pictureimport::pdf(path, DeckBuilder(), s(u"Media"_s), sign); }); }); };
        QCOMPARE(read(data(u"locked.pdf"_s)), Failure(Kind::Locked, u"locked.pdf"_s));
        QCOMPARE(read(s.write(u"bad.pdf"_s, u"%PDF-nothing")), Failure(Kind::Unreadable, u"bad.pdf"_s));
        StopSign stop;
        stop.stop();
        bool stopped = false;
        try { read(s.write(u"Stop.pdf"_s, pdf(3)), stop); } catch (const Stopped &) { stopped = true; }
        QVERIFY(stopped);
        QCOMPARE(s.files(u"Media"_s), QStringList{u"Pages"_s});
    }
    void picturesBecomeSlides()
    {
        const Scratch s;
        const QString a = s.picture(u"one/View.png"_s, 1000, 1000), b = s.picture(u"two/View.png"_s, 1920, 1080, Qt::red), bad = s.write(u"note.png"_s, u"text");
        const auto before = fingerprint(s(u"one"_s));
        const auto r = pictureimport::pictures({a, bad, b}, u"Views"_s, DeckBuilder(), false, s(u"Media"_s), true);
        QCOMPARE(r.skipped, QStringList{u"note.png"_s});
        QCOMPARE(r.presentation.cues.size(), 2);
        auto element = [](const ProPresentation &p, int i) { return p.cues[i].slide()->elements().first(); };
        auto file = [&](const ProPresentation &p, int i) { return element(p, i).fillMedia()->url()->toLocalFile(); };
        QVERIFY(element(r.presentation, 0).frame() == ProRect(420, 0, 1080, 1080));
        QCOMPARE(file(r.presentation, 0), s(u"Media/Views/View.png"_s));
        QCOMPARE(content(file(r.presentation, 1)), content(b));
        QCOMPARE(fingerprint(s(u"one"_s)), before);
        const auto fills = pictureimport::pictures({s.picture(u"x.png"_s, 1000, 1000)}, u"Fill"_s, DeckBuilder(), true, s(u"Media"_s), true);
        QVERIFY(element(fills.presentation, 0).frame() == ProRect(0, -420, 1920, 1920));
        QCOMPARE(failure([&] { pictureimport::pictures({bad}, u"None"_s, DeckBuilder(), false, s(u"Media"_s)); })->kind, Kind::Unreadable);
        QCOMPARE(s.files(u"Media"_s), (QStringList{u"Fill"_s, u"Views"_s}));
    }
};
AMVON_TEST(DocumentTests)

class MediaLinkTests : public QObject {
    Q_OBJECT
private slots:
    void everyPlaceIsFoundAndNothingElseChanges()
    {
        const QUrl a = QUrl::fromLocalFile(u"/Volumes/Old disk/Лес и река.png"_s), b = QUrl::fromLocalFile(u"/Volumes/Old disk/song.mp3"_s), now = QUrl::fromLocalFile(u"/tmp/New place/лес.png"_s);
        const DeckBuilder builder;
        auto p = builder.presentation(u"Song"_s, QList<DeckBuilder::Section>{{u"Verse 1"_s, {builder.cue(builder.boxes({{u"Original"_s, u"first line"_s}})), builder.cue(QList<ProElement>{builder.picture(a, {640, 360})}, {})}}});
        ProMedia sound(b, ProMedia::Content::Audio);
        sound.raw.setString(901, u"unknown"_s);
        auto actions = p.cues[1].actions();
        ProAction x(ProAction::Media);
        x.raw.setMessage(20, sound.raw);
        actions.append(x);
        p.cues[1].setActions(actions);
        p.raw.setString(777, u"keep me"_s);
        const auto before = again(p);
        const auto r = medialink::references(before);
        QCOMPARE(r.size(), 2);
        QCOMPARE(medialink::references(before.encoded()).size(), 2);
        for (const auto &m : r) QCOMPARE(m.kind, m.url == a ? MediaKind::Image : MediaKind::Audio);
        QCOMPARE(r.first().pixels, std::optional(ProSize(640, 360)));
        auto after = before;
        QCOMPARE(medialink::replace(after, [&](const MediaReference &m) { return m.url == a ? std::optional(now) : std::nullopt; }), 2); // each media stores its place twice
        const auto q = again(after);
        QCOMPARE(QSet<QUrl>({medialink::references(q)[0].url, medialink::references(q)[1].url}), QSet<QUrl>({now, b}));
        QCOMPARE(q.raw.string(777), u"keep me"_s);
        QCOMPARE(texts(q), texts(before));
        auto back = q;
        medialink::replace(back, [&](const MediaReference &m) { return m.url == now ? std::optional(a) : std::nullopt; });
        QCOMPARE(back.encoded(), before.encoded());
        auto same = before;
        QCOMPARE(medialink::replace(same, [](const MediaReference &) { return std::nullopt; }), 0);
        QCOMPARE(same.encoded(), before.encoded());
        QCOMPARE(failure([] { medialink::references(QByteArray("\xFF\xFF\xFF")); })->kind, Kind::Unreadable);
    }
    void matchesAreRanked()
    {
        const Scratch s;
        s.picture(u"a/photo.png"_s, 640, 360);
        s.picture(u"b/Photo.PNG"_s, 100, 100);
        s.write(u"c/photo.jpg"_s, png(5, 5));
        s.picture(u"c/other.png"_s);
        s.write(u"c/photo.txt"_s, u"x");
        MediaSearch m;
        m.add(s());
        QCOMPARE(m.fileCount(), 4);
        MediaReference r;
        r.url = QUrl::fromLocalFile(u"/gone/photo.png"_s);
        r.kind = MediaKind::Image;
        r.pixels = ProSize(640, 360);
        const auto found = m.matches(r);
        using Q = MediaSearch::Quality;
        QCOMPARE(found.size(), 3);
        QVERIFY(found[0].quality == Q::Confirmed && found[1].quality == Q::SameName && found[2].quality == Q::SimilarName);
        QVERIFY(found[0].path.endsWith(u"a/photo.png"));
        r.url = QUrl::fromLocalFile(u"/gone/none.png"_s);
        QVERIFY(m.matches(r).isEmpty());
    }
    /// A path of another computer is looked for at the same place below this user's home.
    void placesOfOtherComputersAreUnderstood()
    {
        auto home = [](const QUrl &u, int root = 0, const QString &below = {}) { MediaReference r; r.url = u; r.root = root; r.below = below; return medialink::atHome(r); };
        QCOMPARE(home(QUrl(u"file:///Users/anna/Movies/Loops/sea.mp4"_s)), medialink::root(7) + u"/Loops/sea.mp4"_s);
        QCOMPARE(home(QUrl(u"file:///C:/Users/anna/Videos/sea.mp4"_s)), medialink::root(7) + u"/sea.mp4"_s);
        QCOMPARE(home(QUrl(u"file:///C:/Users/anna/OneDrive/Pictures/sea.png"_s)), medialink::root(6) + u"/sea.png"_s);
        QCOMPARE(home(QUrl(u"file:///Users/anna/Church/sea.mp4"_s)), medialink::root(2) + u"/Church/sea.mp4"_s);
        QCOMPARE(home(QUrl(u"file:///D:/x/sea.mp4"_s), 4, u"sea.mp4"_s), medialink::root(4) + u"/sea.mp4"_s);
        QVERIFY(home(QUrl(u"file:///Volumes/Disk/sea.mp4"_s)).isEmpty());
        MediaReference r;
        r.url = QUrl(u"file:///D:/x/sea.mp4"_s);
        QCOMPARE(r.path(), u"D:/x/sea.mp4"_s);
    }
    void filesTellTheirSizeAndLength()
    {
        const Scratch s;
        QVERIFY(mediafacts::pictureSize(s.picture(u"a.png"_s, 30, 20)) == ProSize(30, 20));
        QVERIFY(!mediafacts::pictureSize(s.write(u"b.png"_s, u"nothing")));
        QByteArray wav = QByteArray("RIFF\0\0\0\0WAVEfmt \x10\0\0\0\1\0\1\0\x40\x1F\0\0\x80\x3E\0\0\2\0\x10\0", 36) + QByteArray("data\0\x7D\0\0", 8) + QByteArray(32000, 0);
        QCOMPARE(mediafacts::film(s.write(u"a.wav"_s, wav))->seconds, 2.0);
        auto box = [](const QByteArray &type, const QByteArray &d) { QByteArray n(4, 0); qToBigEndian(quint32(d.size() + 8), n.data()); return n + type + d; };
        const QByteArray mvhd = QByteArray(12, 0) + QByteArray("\0\0\3\xE8\0\0\x1D\x4C", 8) + QByteArray(80, 0);
        const QByteArray tkhd = QByteArray(76, 0) + QByteArray("\7\x80\0\0\4\x38\0\0", 8);
        const auto f = mediafacts::film(s.write(u"a.mp4"_s, box("ftyp", "isom0000") + box("moov", box("mvhd", mvhd) + box("trak", box("tkhd", tkhd)))));
        QCOMPARE(f->seconds, 7.5);
        QVERIFY(f->pixels == ProSize(1920, 1080));
        // Damaged ones say nothing, and never crash.
        const QByteArray whole = content(s(u"a.mp4"_s));
        for (int i = 0; i < whole.size(); i += 3) { mediafacts::film(s.write(u"c.mp4"_s, whole.left(i))); QByteArray d = whole; d[i] = char(0xFF); mediafacts::film(s.write(u"c.mp4"_s, d)); }
        QVERIFY(!mediafacts::film(s.write(u"d.mp4"_s, u"text")));
    }
};
AMVON_TEST(MediaLinkTests)
#include "ImportTests.moc"
