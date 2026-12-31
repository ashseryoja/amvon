#include "Desk.h"
#include "Core/WindowUndo.h"
#include "Interchange/Bible/ScriptureLook.h"
#include "Render/RichText.h"
#include "Render/SlideRenderer.h"

using namespace amvon;
using namespace amvon::tests;
using namespace Qt::StringLiterals;

/// The look of verses: the words and the reference, each on its own.
class BibleLookTests : public QObject {
    Q_OBJECT
    using Entry = BibleFields::Entry;
    using Part = BibleLook::Part;
    static ProColor colorOf(const std::optional<ProElement> &e) { return e ? RichText::styled(*e).styleAt(0).character.color : ProColor(); }
    static Bible oneBook(const QString &long_) { Bible b; b.name = u"Long"_s; b.abbreviation = u"L"_s; b.language = u"hy"_s; b.books = {{u"JHN"_s, u"Հովհաննես"_s, {{{1, long_}, {2, u"Short"_s}}}}}; return b; }
    static QString numbered(int n) { QStringList l; for (int i = 1; i <= n; ++i) l.append(u"word%1"_s.arg(i)); return l.join(u' '); }
private slots:
    void eachPartOnItsOwn()
    {
        namespace sl = scripturelook; using P = sl::Part;
        const auto s = sl::standard({1920, 1080}, songStyle(oneSeen()));
        const auto l = s.elements(); const auto v = l.value(sl::index(P::Verse, s)), r = l.value(sl::index(P::Reference, s)); QVERIFY(sl::index(P::Verse, s) >= 0 && sl::index(P::Reference, s) >= 0);
        // It begins in the place and the font of the style, the reference smaller and under the words.
        const auto a = v.frame(), b = r.frame(); QVERIFY(a.x == 90 && a.y == 0 && a.width == 1735 && b.x == 90 && b.width == 1735); QVERIFY(a.y + a.height <= b.y && b.y + b.height <= 451);
        const auto x = RichText::baseStyle(v).character, y = RichText::baseStyle(r).character; QCOMPARE(x.font, y.font); QVERIFY(x.size > y.size); QVERIFY(v.id() != r.id());
        ProElement e = r;
        sl::setFamily(e, u"Arial"_s); sl::setSize(e, 40); sl::setTraits(e, false, true); sl::setShadow(e, true);
        sl::change(e, [](TextStyle &t) { t.character.color = ProColor(QColor(Qt::red)); t.character.caps = ProElement::Capitalization::AllCaps; t.paragraph.alignment = ProElement::Alignment::Right; t.paragraph.lineHeightMultiple = 1.2; });
        auto t = RichText::baseStyle(e);
        QCOMPARE(fontbook::familyOf(t.character.font), u"Arial"_s); QCOMPARE(t.character.size, 40.0); QVERIFY(!fontbook::isBold(t.character.font) && fontbook::isItalic(t.character.font)); QCOMPARE(t.character.color, ProColor(QColor(Qt::red)));
        QCOMPARE(t.character.caps, ProElement::Capitalization::AllCaps); QCOMPARE(t.paragraph.alignment, ProElement::Alignment::Right); QCOMPARE(t.paragraph.lineHeightMultiple, 1.2); QVERIFY(e.textShadowEnabled() && e.textShadow().opacity > 0); QCOMPARE(RichText::plain(e), u"Reference"_s);
        sl::setTraits(e, true, {}); t = RichText::baseStyle(e); QVERIFY(fontbook::isBold(t.character.font) && fontbook::isItalic(t.character.font));
        // Without any style there is a plain one on the whole screen.
        const auto bare = sl::standard({1280, 720}, {}); const auto k = bare.elements(); QCOMPARE(bare.size(), ProSize(1280, 720)); QCOMPARE(k.size(), 2); QCOMPARE(k[0].name(), u"Verse"_s); QCOMPARE(k[1].name(), u"Reference"_s); QVERIFY(k[1].frame().y > 500 && k[1].frame().y + k[1].frame().height < 720);
    }
    void fromTheSlideEditor()
    {
        auto names = [](const ProSlide &s) { QStringList o; for (const auto &e : s.elements()) o.append(e.name()); return o; };
        auto s = scripturelook::standard({1920, 1080}, {});
        ProElement bar(u"Line"_s, ProRect{0, 800, 1920, 4}); bar.setFillEnabled(true);
        auto l = s.elements(); l.removeLast(); l.prepend(bar); s.setElements(l); s.setDrawsBackground(true); s.setBackground(ProColor(QColor(Qt::red)));
        const auto look = scripturelook::repaired(s); QCOMPARE(names(look), QStringList({u"Line"_s, u"Verse"_s, u"Reference"_s})); QCOMPARE(scripturelook::repaired(look), look);
        // Shapes and background go under the words once, however often the look is put on.
        DeckBuilder b; b.setLook(look); ScriptureOptions o; o.reference = ScriptureOptions::Reference::Box;
        ScriptureSlide two; two.title = u"t"_s; two.texts = QStringList{u"words"_s, u"other words"_s}; two.references = QStringList{u"Here 1:1"_s, u"There 1:1"_s};
        ProSlide slide = *scripture::cue(two, o, b).slide();
        for (int i = 0; i < 2; ++i) { slide = theming::scripture(look, slide); QCOMPARE(names(slide), QStringList({u"Line"_s, u"Original"_s, u"Armenian"_s, u"Reference"_s})); QVERIFY(slide.drawsBackground()); QCOMPARE(slide.background(), ProColor(QColor(Qt::red))); }
        // Two translations share the place of the verse, one above the other.
        const auto e = slide.elements(); const auto v = look.elements()[1].frame(), x = e[1].frame(), y = e[2].frame();
        QVERIFY(x.y == v.y && x.y + x.height < y.y && qAbs(y.y + y.height - v.y - v.height) < 1); QCOMPARE(plain::text(e[3]), u"Here 1:1 · There 1:1"_s); QCOMPARE(e[3].frame(), look.elements()[2].frame());
        for (int i = 1; i < 4; ++i) QCOMPARE(e[i].textScaling(), ProElement::Scaling::FontDown);
    }
    void onTheScreen()
    {
        Desk d(gardenText(), false); Screen on(dress(d)); auto &look = *d.b.look;
        d.b.fields->type(u"ин 3 16"_s, Entry::Book); d.b.show(); QCOMPARE(d.live.slide()->slide.elements().size(), 1); QVERIFY(on.rows(isLight).second <= 113);
        // The verse on air changes at once, and its reference leaves the words.
        look.use(true); QVERIFY(d.live.scriptureLook()); QCOMPARE(d.live.slide()->slide.elements().size(), 2); QCOMPARE(d.b.air()->spot.from, 16); const auto stamp = d.live.slide()->stamp;
        look.arrange(0); look.setPart(0); look.set(u"color"_s, QColor(Qt::red)); look.setPart(1); look.set(u"color"_s, QColor(Qt::green));
        const auto words = on.rows(isRed), name = on.rows(isGreen); QVERIFY2(words.first > 20 && words.second < 212 && name.first > 215 && name.second < 250, qPrintable(u"%1–%2, %3–%4"_s.arg(words.first).arg(words.second).arg(name.first).arg(name.second)));
        QCOMPARE(on.rows([](const QColor &c) { return isLight(c) && !isRed(c) && !isGreen(c) && c.blueF() > 0.5; }).first, -1);
        // One part moves, the other stays. Nothing has to be shown again.
        look.set(u"y"_s, 10.0); QVERIFY(on.rows(isGreen).second < 35); QCOMPARE(on.rows(isRed), words); QCOMPARE(d.live.slide()->stamp, stamp);
        look.setPart(0); look.setFit({{u"fills"_s, false}, {u"size"_s, 40.0}}); const auto less = on.rows(isRed); QVERIFY(less.second - less.first < words.second - words.first); QVERIFY(on.rows(isGreen).second < 35);
        // The next verse wears it as well, songs do not.
        d.b.step(1); QCOMPARE(d.b.air()->spot.from, 17); QCOMPARE(d.words(u"Reference"_s), u"Հովհաննես 3:17"_s); QVERIFY(on.rows(isRed).first >= 0 && on.rows(isGreen).first >= 0);
        auto song = *d.live.slide(); song.fits = false; d.live.setSlide(song); QVERIFY(on.rows(isRed).first < 0 && on.rows(isGreen).first < 0); song.fits = true; d.live.setSlide(song);
        look.use(false); QVERIFY(!d.live.scriptureLook()); QCOMPARE(d.live.slide()->slide.elements().size(), 1); QVERIFY(on.rows(isRed).first < 0 && on.rows(isGreen).first < 0); QVERIFY(on.rows(isLight).second <= 113);
        look.use(true); QVERIFY2(on.rows(isRed).first >= 0, "the look was kept meanwhile");
    }
    void referenceOnAndOff()
    {
        Desk d(oneBook(u"Over the river and under the trees we go. "_s.repeated(12)), false);
        d.b.look->use(true); d.b.fields->type(u"ин 1 1"_s, Entry::Book); d.b.show(); QCOMPARE(d.b.air()->parts, 2); QCOMPARE(d.words(u"Reference"_s), u"Հովհաննես 1:1"_s);
        d.b.look->setAddsTranslation(true); QCOMPARE(d.words(u"Reference"_s), u"Հովհաննես 1:1 (L)"_s);
        d.b.look->setHasReference(false); QVERIFY(!d.element(u"Reference"_s)); QCOMPARE(d.b.air()->part, 1);
        // A change of the look in the middle of a long verse does not lose its second part.
        d.b.look->set(u"lines"_s, 1.1); d.b.step(1); QCOMPARE(d.b.air()->part, 2); QCOMPARE(d.b.air()->spot.from, 1); QCOMPARE(d.b.spot().from, 1); d.b.step(1); QCOMPARE(d.b.air()->spot.from, 2);
        d.b.step(-1); QCOMPARE(d.b.air()->part, 2);
    }
    /// Its window has an undo of its own: what is dragged or typed is one step, and “Start over” can be taken back from the message too.
    void itsOwnUndo()
    {
        Desk d; auto &l = *d.b.look; auto *u = l.undo(); auto *notices = d.c.ui()->notices(); l.use(true); const auto first = *l.slide();
        l.set(u"capitals"_s, true); l.set(u"capitals"_s, false); QVERIFY(u->undo()); QCOMPARE(l.style()[u"capitals"_s].toBool(), true); QVERIFY(u->undo()); QVERIFY(*l.slide() == first);
        for (int i = 1; i < 9; ++i) l.place(0, QRectF(10 * i, 20, 900, 500)); for (int i = 1; i < 9; ++i) l.set(u"lines"_s, 1 + i / 10.0);
        const auto moved = *l.slide(); QVERIFY(u->undo()); QCOMPARE(l.style()[u"x"_s].toDouble(), 80.0); QVERIFY(u->undo()); QVERIFY2(*l.slide() == first, "a drag is one step"); QVERIFY(u->redo() && u->redo()); QVERIFY(*l.slide() == moved);
        l.arrange(2); QVERIFY(u->undo()); QVERIFY2(*l.slide() == moved, "both boxes at once");
        l.startOver(); QVERIFY(*l.slide() != moved); QVERIFY(notices->now()); notices->act(); QVERIFY(*l.slide() == moved); QVERIFY(!notices->now());
        // What the verse says, and the look as a whole.
        l.setPart(1); l.setHasReference(false); QVERIFY(!l.hasReference()); QVERIFY(u->undo()); QVERIFY(l.hasReference()); l.use(false); QVERIFY(!d.live.scriptureLook()); QVERIFY(u->undo()); QVERIFY(l.isOwn() && d.live.scriptureLook() == moved);
        QVERIFY2(!d.c.undo()->canUndo(), "nothing of it in the main window");
    }
    /// The message with its way out lies over the open window too, and Ctrl+Z there means the look.
    void takenBackFromTheMessage()
    {
        Desk d; auto &l = *d.b.look; l.use(true); l.set(u"color"_s, QColor(Qt::red)); const auto red = *l.slide();
        QQmlComponent q(&d.engine); q.setData("import QtQuick\nItem { Notice {} }", QUrl::fromLocalFile(data(u"../../src/App/qml/Here.qml"_s))); auto *over = qobject_cast<QQuickItem *>(q.beginCreate(d.engine.rootContext())); QVERIFY2(over, qPrintable(q.errorString())); over->setParent(d.w.contentItem()); over->setParentItem(d.w.contentItem()); q.completeCreate();
        d.b.setEditsLook(true); d.settle(); const auto old = std::exchange(WindowUndo::front, [&] { return static_cast<QWindow *>(&d.w); }); QCOMPARE(WindowUndo::inFront(), l.undo());
        l.startOver(); QTest::qWait(300); d.w.grabWindow(); d.settle(); d.w.grabWindow();
        std::function<QQuickItem *(QQuickItem *)> find = [&](QQuickItem *i) -> QQuickItem * { if (i->isVisible() && i->property("text").toString() == u"Undo" && i->inherits("QQuickAbstractButton")) return i; for (auto *x : i->childItems()) if (auto *r = find(x)) return r; return nullptr; };
        auto *undo = find(d.w.contentItem()->parentItem() ? d.w.contentItem()->parentItem() : d.w.contentItem()); QVERIFY(undo); const auto at = undo->mapToScene({undo->width() / 2, undo->height() / 2}).toPoint();
        QTest::mouseClick(&d.w, Qt::LeftButton, {}, at); QVERIFY(*l.slide() == red); QVERIFY(!d.c.ui()->notices()->now()); QVERIFY2(d.b.editsLook(), "the window stays open");
        d.b.setEditsLook(false); QTest::qWait(300); QVERIFY(!WindowUndo::inFront()); WindowUndo::front = old; QVERIFY2(d.warnings.isEmpty(), qPrintable(d.warnings.join(u'\n')));
    }
    void kept()
    {
        Desk d(gardenText(), false); auto &look = *d.b.look;
        QVERIFY(!d.live.scriptureLook() && !look.isOwn()); d.b.changeOptions([](ScriptureOptions &o) { o.versesPerSlide = 2; });
        look.use(true); look.setPart(1); look.set(u"color"_s, QColor(Qt::green));
        QTRY_COMPARE(d.b.options().look.value_or(QByteArray()), look.slide()->raw.encoded());
        d.m.settings.flush(); { Workspace w(d.s(u"Workspace"_s)); AppContext c(&w); InterchangeModel again(&c); QVERIFY(again.bible->look->isOwn()); QCOMPARE(again.bible->look->slide(), look.slide()); QCOMPARE(c.live()->scriptureLook(), look.slide()); }
        look.startOver(); QCOMPARE(colorOf(look.element(Part::Reference)), ProColor(1, 1, 1));
    }
    void filesHaveTheLook()
    {
        Desk d(gardenText(), false); auto &look = *d.b.look;
        look.use(true); look.set(u"color"_s, QColor(Qt::red));
        d.b.fields->type(u"ин 3 16"_s, Entry::Book); d.b.save(); QTRY_VERIFY(!d.b.savedPath().isEmpty()); const auto p = ProPresentation::parse(content(d.b.savedPath())).value(); const auto e = p.cues[0].slide()->elements(); QVERIFY(p.isScripture());
        // ProPresenter shows the file the same way: the look is in it.
        QCOMPARE(e.size(), 2); QCOMPARE(e[0].name(), u"Original"_s); QCOMPARE(e[1].name(), u"Reference"_s); QCOMPARE(colorOf(e[0]), ProColor(QColor(Qt::red))); QCOMPARE(colorOf(e[1]), ProColor(1, 1, 1)); QVERIFY(e[0].frame() == look.element(Part::Verse)->frame()); QVERIFY(e[1].frame() == look.element(Part::Reference)->frame());
    }
    void besideThePage()
    {
        Desk d; d.b.setEditsLook(true); d.settle(); QVERIFY(!d.b.look->isOwn()); d.b.look->use(true); d.settle();
        // The fields go on working while the look is open, and the picture follows the chosen verse.
        d.b.fields->focus(Entry::Book); d.keys(u"ин⇥3⇥16↩"_s); QCOMPARE(d.words(u"Reference"_s), u"Հովհաննես 3:16"_s);
        const auto s = d.b.slides.sample(d.b.spot()); QVERIFY(s); QCOMPARE(plain::text(s->slide.elements().first()), u"Հովհաննես line 3 16 by the river"_s); QVERIFY(s->slide.elements().first().frame() == d.b.look->element(Part::Verse)->frame());
        d.b.look->setPart(1); d.settle(); d.b.look->setHasReference(false); d.settle(); QCOMPARE(d.b.slides.sample(d.b.spot())->slide.elements().size(), 1); d.b.setEditsLook(false); d.settle(); QCOMPARE(d.warnings, QStringList());
    }
    void arranging()
    {
        Desk d(gardenText(), false); auto &l = *d.b.look; l.use(true);
        for (int p = 0; p < 3; ++p) { l.arrange(p); const auto v = l.element(Part::Verse)->frame(), r = l.element(Part::Reference)->frame(); QVERIFY(v.y + v.height <= r.y && r.y + r.height <= 1080 && v.x == r.x); }
        QVERIFY(l.element(Part::Verse)->frame().y > 540);
        // From the canvas.
        l.place(0, {200, 100, 900, 400}); QCOMPARE(l.element(Part::Verse)->frame(), ProRect(200, 100, 900, 400)); QCOMPARE(l.property("boxes").toList()[0].toMap()[u"x"_s].toDouble(), 200);
    }
    /// Letters that must not get smaller: the verse goes on to the next slide, and no word is lost.
    void whatDoesNotFitGoesOn()
    {
        const auto text = numbered(70); Desk d(oneBook(text), false); auto &l = *d.b.look;
        d.b.changeOptions([](ScriptureOptions &o) { o.longest = 0; }); l.use(true); l.arrange(2); auto words = [&] { return d.words(u"Original"_s); };
        d.b.fields->type(u"ин 1 1"_s, Entry::Book); d.b.show(); QCOMPARE(d.b.air()->parts, 1); QCOMPARE(words(), text);
        // A change that needs no other division does not touch the slide on air.
        const auto stamp = d.live.slide()->stamp; l.setFit({{u"smallest"_s, 12.0}}); d.b.refit(); l.set(u"color"_s, QColor(Qt::red)); d.b.refit(); QCOMPARE(d.live.slide()->stamp, stamp);
        l.setFit({{u"smallest"_s, 70.0}}); d.b.refit(); const int parts = d.b.air()->parts; QVERIFY(parts > 1 && parts < 9); QCOMPARE(d.b.air()->part, 1); QCOMPARE(d.b.slides.sample(d.b.spot())->parts, parts);
        // Every part fits its box on the screen, and together they are the whole verse.
        QStringList said;
        for (int k = 1; k <= parts; ++k) {
            QCOMPARE(d.b.air()->part, k); said.append(words()); const auto shown = theming::scripture(*d.live.scriptureLook(), d.live.slide()->slide);
            for (const auto &e : shown.elements()) if (!RichText::plain(e).isEmpty()) { QVERIFY(!TextLayout::overflows(e)); if (e.name() == u"Original") QVERIFY(TextFit::shown(e) >= 69.9); }
            d.b.step(1);
        }
        QCOMPARE(said.join(u' '), text); QCOMPARE(words(), u"Short"_s); QCOMPARE(d.b.extreme(true).from, 1); QCOMPARE(d.b.extreme(false).from, 2);
        // A fixed size works the same. A box too low for one line divides nothing.
        l.setFit({{u"fills"_s, false}, {u"size"_s, 40.0}}); d.b.fields->type(u"ин 1 1"_s, Entry::Book); d.b.show(); const int fixed = d.b.air()->parts; QVERIFY(fixed >= 1 && fixed <= parts);
        l.setFit({{u"size"_s, 900.0}}); d.b.show(); QCOMPARE(d.b.air()->parts, 1); l.setFit({{u"fills"_s, true}, {u"largest"_s, QVariant()}}); d.b.show(); QCOMPARE(d.b.air()->parts, 1);
        // Saved files are divided in the same way.
        l.setFit({{u"smallest"_s, 70.0}}); d.b.save(); QTRY_VERIFY(!d.b.savedPath().isEmpty()); QCOMPARE(int(ProPresentation::parse(content(d.b.savedPath()))->cues.size()), parts);
    }
    void longChaptersStayQuick()
    {
        const auto verse = u"Over the river and under the trees we go, and nobody knows how far it is to the end of the road. "_s; Bible b; b.name = u"Long"_s; b.language = u"hy"_s; Bible::Chapter c; for (int i = 1; i <= 176; ++i) c.append({i, verse.repeated(1 + i % 3)}); b.books = {{u"PSA"_s, u"Սաղմոս"_s, {c}}};
        Desk d(b, false); auto &l = *d.b.look; l.use(true); l.arrange(1); l.setFit({{u"fills"_s, false}, {u"size"_s, 90.0}});
        QElapsedTimer t; t.start(); d.b.fields->type(u"սաղմոս 1 1"_s, Entry::Book); d.b.show(); qInfo("longest chapter, fixed size: %lld ms", t.elapsed()); QVERIFY(d.b.air()); QVERIFY(t.elapsed() < 1500);
    }
};
AMVON_TEST(BibleLookTests)

/// A translation from a website, step by step. The site is made up and inside the test.
class BibleSiteSteps : public QObject {
    Q_OBJECT
    using Step = SiteModel::Step;
private slots:
    void takeThenUpdate()
    {
        Scratch s; Workspace ws(s(u"Workspace"_s)); AppContext c(&ws); InterchangeModel m(&c); auto &b = *m.bible; auto &site = *b.site; auto came = [&] { return QTest::qWaitFor([&] { return site.step() != Step::Loading; }); };
        QVERIFY(m.options().bibleSite.isEmpty() || m.options().bibleSite == BibleSite::home()); m.change([](InterchangeSettings &o) { o.bibleSite = u"garden.example"_s; }); FakeSite f; f.correct({FakeSite::record(u"1_1"_s, QStringList{u"Book 1 chapter 1 line 1"_s, u"Corrected"_s})}); site.get = f.get(); QStringList discarded; m.shelf.discard = [&](const QString &p) { discarded.append(QFileInfo(p).fileName()); QFile::remove(p); };
        site.start(); QVERIFY(site.isOpen()); site.load(); QVERIFY(came()); QVERIFY2(site.compared(), qPrintable(site.problemText())); QCOMPARE(site.compared()->second.verses.size(), 1); QVERIFY2(m.shelf.list.items().isEmpty(), "nothing is added yet");
        site.confirm(); QTRY_VERIFY(!site.isOpen()); QCOMPARE(m.shelf.list.items().size(), 1); const auto i = m.shelf.list.items().first(); QCOMPARE(i.site.value_or(QString()), u"https://garden.example/"_s); QCOMPARE(i.verses, 135); QCOMPARE(i.source, u"garden.example"_s); QTRY_VERIFY(b.first()); QCOMPARE(b.first()->bible.book(u"GEN"_s)->chapters[0][1].text, u"Corrected"_s);
        const auto file = s(u"Workspace/Bibles/"_s + i.id.toString(QUuid::WithoutBraces).toUpper() + u".json"_s); QVERIFY(QFile::exists(file));
        // The same text again: nothing to do.
        site.check(i); QVERIFY(came()); QVERIFY(site.compared() && site.compared()->second.verses.isEmpty() && site.compared()->second.names.isEmpty()); site.close();
        // A broken download leaves the text alone.
        const auto old = content(file); auto broken = f; broken.files.remove(u"garden.example/data/json/b07.json"_s); site.get = broken.get(); site.check(i); QVERIFY(came()); QVERIFY2(site.problemText().contains(u"Nothing was changed"_s), qPrintable(site.problemText())); QCOMPARE(content(file), old); site.close();
        // Changes are shown first and replace the text only when confirmed.
        f.correct({FakeSite::record(u"1_1"_s, QStringList{u"Corrected again"_s, u"Corrected"_s})}); site.get = f.get(); b.fields->type(u"Genesis 1:1"_s, BibleFields::Entry::Book);
        site.check(i); QVERIFY(came()); QVERIFY(site.compared()); QCOMPARE(site.compared()->second.verses.size(), 1); QCOMPARE(site.compared()->second.verses.first().after.value_or(QString()), u"Corrected again"_s); QCOMPARE(content(file), old);
        site.confirm(); QTRY_VERIFY(!site.isOpen()); QCOMPARE(m.shelf.list.items().size(), 1); QCOMPARE(m.shelf.list.items().first().id, i.id); QVERIFY(m.shelf.list.items().first().fingerprint != i.fingerprint); QTRY_COMPARE(b.first()->bible.book(u"GEN"_s)->chapters[0][0].text, u"Corrected again"_s); QCOMPARE(QDir(s(u"Workspace/Bibles"_s)).entryList(QDir::Files).size(), 1); QCOMPARE(discarded.size(), 1); QVERIFY(discarded[0].startsWith(u"Garden Text "_s));
        m.settings.flush();
    }
    void stopping()
    {
        Scratch s; Workspace ws(s(u"Workspace"_s)); AppContext c(&ws); InterchangeModel m(&c); auto &site = *m.bible->site;
        site.get = [](const QUrl &, qint64, const StopSign &sign) -> BibleSite::Answer { for (int i = 0; i < 500; ++i) { sign.check(); QThread::msleep(10); } return {200, {}}; }; m.change([](InterchangeSettings &o) { o.bibleSite = u"garden.example"_s; }); site.start(); site.load(); QVERIFY(site.step() == Step::Loading);
        site.cancel(); QVERIFY(site.step() == Step::Address); QTest::qWait(50); QVERIFY(site.problemText().isEmpty() && site.isOpen()); site.close(); QVERIFY(!site.isOpen());
        m.change([](InterchangeSettings &o) { o.bibleSite = u"http://garden.example"_s; }); site.start(); site.load(); QTRY_VERIFY(!site.problemText().isEmpty()); QCOMPARE(site.problemText(), Failure(Failure::Kind::SiteNotSecure).text());
        m.settings.flush();
    }
    /// The fields mean the numbers of this Bible, and the page says when the other tradition has another one.
    void numbersOfPsalms()
    {
        auto text = FakeBible::psalms({{9, 20}, {10, 18}, {23, 6}, {51, 19}, {114, 8}, {115, 18}, {116, 19}, {147, 20}}, u"hy"_s); text.books[0].name = u"Սաղմոս"_s; Desk d(text, false); auto &b = d.b; using E = BibleFields::Entry; auto hint = [&] { return b.fields->hint() ? b.fields->hint()->text : QString(); };
        b.fields->type(u"Пс"_s, E::Book); QCOMPARE(hint(), QString()); b.fields->type(u"22"_s, E::Chapter);
        QCOMPARE(d.chosen(), u"Սաղմոս 22:1"_s); QCOMPARE(hint(), u"Псалом 22 of a Russian Bible is 23 here"_s); b.fields->useHint(); QCOMPARE(d.chosen(), u"Սաղմոս 23:1"_s); QVERIFY(!b.fields->hint());
        b.fields->type(u"Пс 22 4"_s, E::Book); QCOMPARE(hint(), u"Псалом 22:4 of a Russian Bible is 23:4 here"_s); b.fields->type(u"Սաղմոս 22"_s, E::Book); QVERIFY(!b.fields->hint()); b.fields->type(u"Пс 5"_s, E::Book); QVERIFY(!b.fields->hint());
    }
};
AMVON_TEST(BibleSiteSteps)
#include "BibleLookTests.moc"
