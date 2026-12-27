#include "Page.h"
#include "EditorUI/QuickStyle.h"
#include "EditorUI/Themes.h"
#include <QDir>
#include <QSettings>

/// Theme files, the window with them, and restyling many slides at once.
class ThemeTests : public QObject {
    Q_OBJECT
    static ThemeStore *store(Desk &d, QObject *parent)
    {
        auto *s = new ThemeStore(&d.ws, parent);
        // A Recycle Bin of these tests.
        s->discard = [bin = d.dir.filePath(QStringLiteral("Bin"))](const QString &p) { QDir().mkpath(bin); return QDir().rename(p, bin + u'/' + QFileInfo(p).fileName()); };
        return s;
    }
    static double size(const ProElement &e) { return RichText::styled(e).styleAt(0).character.size; }
    static QString words(const ProElement &e) { return RichText::styled(e).text; }
private slots:
    void init() { QSettings().clear(); }
    void createRenameDuplicateDelete()
    {
        Desk d;
        auto *s = store(d, &d.ws);
        QCOMPARE(s->create("Evening"), QString("Evening"));
        QCOMPARE(s->create("Evening"), QString("Evening 2"));
        QCOMPARE(s->names(), (QStringList{"Evening", "Evening 2"}));
        const QString id = d.ws.theme("Evening")->slides[0].id();
        LookSpec look;
        look.name = "Main";
        LookSpec::Screen screen;
        screen.theme = ThemeReference{"Evening", id};
        look.screens.insert(QUuid::createUuid(), screen);
        d.ws.looks.set({look});
        const auto used = [&] { return d.ws.looks.items()[0].screens.cbegin()->theme->theme; };
        QCOMPARE(s->uses("Evening"), QStringList{QStringLiteral("Look “Main”")});
        QCOMPARE(s->rename("Evening", "Songs/Night"), QString("Songs/Night"));
        QCOMPARE(used(), QString("Songs/Night"));
        QVERIFY(d.ws.themeSlide(ThemeReference{"Songs/Night", id}));
        // Only capitals: a disk that takes both for the same name still gets the new one.
        QCOMPARE(s->rename("Songs/Night", "Songs/NIGHT"), QString("Songs/NIGHT"));
        QVERIFY(s->names().contains("Songs/NIGHT"));
        QCOMPARE(used(), QString("Songs/NIGHT"));
        QCOMPARE(s->rename("Songs/NIGHT", "Songs/Night"), QString("Songs/Night"));
        const QString copy = s->duplicate("Songs/Night");
        QCOMPARE(copy, QString("Songs/Night copy"));
        QVERIFY(d.ws.theme(copy)->slides[0].id() != id);
        QCOMPARE(d.ws.theme(copy)->slides[1].name(), QString("Two languages"));
        s->remove(copy);
        QVERIFY(!s->names().contains(copy));
        QVERIFY(QFileInfo::exists(d.dir.filePath("Bin/Night copy/Theme")));
        QVERIFY(s->error().isEmpty());
        // Names that would lead out of the folder, or that Windows keeps for itself.
        QVERIFY(!s->free("../../escape").contains(".."));
        for (const char *n : {"con", "a:b", "What?", "dots..."}) {
            const QString made = s->create(QString::fromLatin1(n));
            QVERIFY2(!made.isEmpty() && d.ws.theme(made), n);
            QVERIFY(!made.contains(u':') && !made.contains(u'?') && !made.endsWith(u'.') && made.compare("con", Qt::CaseInsensitive));
        }
    }
    void editingSavesUndoesAndKeepsUnknownFields()
    {
        Desk d;
        auto *s = store(d, &d.ws);
        auto t = themes::starter();
        t.raw.setString(90, "future theme");
        t.slides[0].raw.setString(91, "future slide");
        QVERIFY(!s->create("Evening", t).isEmpty());
        auto *h = ThemeHost::open("Evening", *s, &d.ws);
        QVERIFY(h);
        auto *e = d.keep(new SlideEditor(&d.context, h));
        QCOMPARE(e->slides()[1].name, QString("Two languages"));
        e->select({e->elements()[0].id()});
        e->applySelected("Move", [](ProElement &x) { auto f = x.frame(); f.x = 500; x.setFrame(f); });
        e->commit();
        ProShape round;
        round.kind = ProShape::Kind::Ellipse;
        e->insertShape(round, "Circle");
        e->commit();
        h->rename(h->slides()[0].id, "Verse");
        h->save();
        const auto r = *d.ws.theme("Evening");
        QCOMPARE(r.raw.string(90), std::optional<QString>("future theme"));
        QCOMPARE(r.slides[0].raw.string(91), std::optional<QString>("future slide"));
        QCOMPARE(r.slides[0].name(), QString("Verse"));
        QCOMPARE(r.slides[0].slide().elements()[0].frame().x, 500.0);
        for (const auto &x : r.slides[0].slide().elements()) QCOMPARE(x.raw.integer(4).value_or(0) & 1, 1);
        QCOMPARE(QDir(d.ws.backupsPath()).entryList({"Theme Evening*"}).size(), 1);
        h->undo();
        QCOMPARE(h->slides()[0].name, QString("Words"));
        h->undo(); h->undo();
        QVERIFY(!h->canUndo());
        QCOMPARE(h->theme().encoded(), t.encoded());
        e->addSlide(true);
        QCOMPARE(h->theme().slides.size(), 3);
        QCOMPARE(h->theme().slides[1].name(), QString("Words copy"));
        QSet<QString> ids;
        for (const auto &x : h->theme().slides) ids.insert(x.id());
        QCOMPARE(ids.size(), 3);
        const QString first = h->slides()[0].id;
        h->move(first, 1);
        QCOMPARE(h->slides()[1].id, first);
        h->undo();
        e->deleteSlide();
        QCOMPARE(h->theme().slides.size(), 2);
        // Another program wrote the file meanwhile: it is not overwritten, and that is said.
        h->save();
        auto other = t;
        other.raw.setString(90, "someone else");
        QVERIFY(files::write(s->file("Evening"), other.encoded()));
        h->rename(first, "Mine"); h->save();
        QVERIFY(h->error().contains("changed by another program"));
        QCOMPARE(d.ws.theme("Evening")->raw.string(90), std::optional<QString>("someone else"));
    }
    void applyingWritesTheLookAndKeepsWords()
    {
        Desk d(3);
        auto t = themes::starter().slides[1].slide();
        const ProColor red(0.3, 0, 0);
        t.setBackground(red);
        auto l = t.elements();
        restyle(l[0], [](TextStyle &x) { x.character.size = 140; });
        auto line = makeShape("Line", {0, 1000, 1920, 20});
        line.raw.setInt(4, 1);
        setBuildIn(line, ProBuild());
        l.append(line);
        t.setElements(l);
        setBuildOrder(t, {buildIn(line)->id});
        QStringList ids;
        for (const auto &x : d.slide().elements()) ids.append(x.id());
        const auto third = d.slide(2);
        themes::apply(t, d.doc, QSet<QString>{d.doc->content().cues[0].id(), d.doc->content().cues[1].id()});
        const auto p = *ProPresentation::parse(d.doc->content().encoded());
        const auto a = *p.cues[0].slide(), b = *p.cues[1].slide();
        const auto main = *editor::element(a, ids[0]);
        QCOMPARE(words(main), QString("Morning light\nover the hills"));
        QCOMPARE(main.frame(), t.elements()[0].frame());
        QCOMPARE(size(main), 140.0);
        QCOMPARE(main.raw.string(66), std::optional<QString>("future element"));
        QCOMPARE(a.raw.string(77), std::optional<QString>("future slide"));
        QCOMPARE(a.background().color().name(), red.color().name());
        QVERIFY(*p.cues[2].slide() == third);
        const auto named = [](const ProSlide &s) { for (const auto &x : s.elements()) if (x.name() == u"Line") return std::optional(x); return std::optional<ProElement>(); };
        const auto x = named(a), y = named(b);
        QVERIFY(x && y && x->id() != y->id() && x->id() != line.id() && buildIn(*x)->id != buildIn(*y)->id);
        QCOMPARE(buildOrder(a), QStringList{buildIn(*x)->id});
        // Another theme replaces what the first one brought, and it is one step to go back.
        themes::apply(themes::starter().slides[0].slide(), d.doc, std::nullopt);
        QVERIFY(!named(d.slide()));
        QCOMPARE(words(*editor::element(d.slide(), ids[0])), QString("Morning light\nover the hills"));
        QVERIFY(editor::element(d.slide(), ids[1]));
        QCOMPARE(d.changes(), 2);
    }
    void quickStyleReachesTheChosenSlidesAndBoxes()
    {
        Desk d(3);
        QuickStyle m(d.doc, {d.doc->content().cues[0].id(), d.doc->content().cues[1].id()});
        QVERIFY(!m.whole() && m.picked() == 2);
        QCOMPARE(m.names(), (QStringList{"Main", "Translation"}));
        const auto at = [&](int s, int e) { return size(d.slide(s).elements()[e]); };
        m.setBox("Translation");
        QCOMPARE(m.value("fit").toMap().value("size").toDouble(), 48.0);
        m.set("fit", QVariantMap{{"size", 33}});
        QCOMPARE((QList<double>{at(0, 0), at(0, 1), at(1, 1), at(2, 1)}), (QList<double>{96, 33, 33, 48}));
        QCOMPARE(d.doc->undoName(), QString("Text size"));
        m.setBox({}); m.setWhole(true);
        m.set("textShadowOn", true);
        for (int i = 0; i < 3; ++i) for (const auto &e : d.slide(i).elements()) QVERIFY(e.textShadowEnabled());
        QCOMPARE(m.tight(), 0);
        m.set("fit", QVariantMap{{"size", 400}});
        QCOMPARE(m.tight(), 3);
        QCOMPARE(d.changes(), 3);
        QCOMPARE(d.slide().elements()[0].raw.string(66), std::optional<QString>("future element"));
        m.set("letterColor", QColor("#ff8800")); m.set("align", 1); m.set("caps", 1); m.set("family", "Courier New");
        const auto c = RichText::styled(d.slide(2).elements()[0]).styleAt(0);
        QCOMPARE(c.character.color.color().name(), QString("#ff8800"));
        QCOMPARE(int(c.paragraph.alignment), 1);
        QCOMPARE(d.changes(), 7);
    }

    void theButtonOpensThePanel()
    {
        Desk d(3);
        d.context.ui()->setMode("show");
        d.context.documents()->setSelectedCues({d.doc->content().cues[1].id()});
        Page p("QuickStyleButton", {{"x", 200}, {"y", 8}}, {800, 760});
        QVERIFY(p.click("Quick text style")); p.fade();
        p.picture("quick");
        QVERIFY(p.has("1 slide"));
        QVERIFY(p.click("Text shadow")); p.settle();
        QVERIFY(d.slide(1).elements()[0].textShadowEnabled());
        QVERIFY(!d.slide(0).elements()[0].textShadowEnabled());
        QVERIFY(p.click("Whole presentation")); p.settle();
        QVERIFY(p.click("Right")); p.settle();
        QCOMPARE(int(RichText::styled(d.slide(2).elements()[0]).styleAt(0).paragraph.alignment), 1);
        NO_COMPLAINTS(p);
        // Another mode or no presentation: no button.
        d.context.ui()->setMode("edit"); p.fade();
        QVERIFY(!p.page->isVisible());
        d.context.ui()->setMode("show"); p.settle();
        QVERIFY(p.page->isVisible());
        d.context.documents()->setCurrent(nullptr); p.settle();
        QVERIFY(!p.page->isVisible());
        NO_COMPLAINTS(p);
    }
    void theWindow()
    {
        Desk d(3);
        d.context.documents()->setSelectedCues({d.doc->content().cues[1].id()});
        Page p("ThemeWindow", {}, {1000, 640});
        QVERIFY(p.page);
        QVERIFY(p.says("No themes yet"));
        p.picture("themes-empty");
        QVERIFY(p.click("New theme")); p.settle();
        auto *desk = p.part<ThemeDesk>();
        desk->themes()->discard = [bin = d.dir.filePath("Bin")](const QString &x) { QDir().mkpath(bin); return QDir().rename(x, bin + u'/' + QFileInfo(x).fileName()); };
        QCOMPARE(desk->current(), QString("New theme"));
        QVERIFY(p.has("Slide 1 Words") && p.has("Slide 2 Two languages"));
        p.picture("themes");
        NO_COMPLAINTS(p);
        QVERIFY(p.click("New theme", Qt::RightButton)); p.fade(); // the plus is hidden behind the same name: the row lies later
        QVERIFY(p.click("Rename…")); p.fade();
        p.picture("theme-rename");
        QVERIFY(p.write("Name", "Evening")); p.fade();
        QCOMPARE(desk->current(), QString("Evening"));
        QVERIFY(p.click("Slide 2 Two languages")); p.settle();
        QVERIFY(p.click("Slide 2 Two languages", Qt::RightButton)); p.fade();
        QVERIFY(p.click("Move up")); p.fade();
        QCOMPARE(desk->editor()->slides()[0].name, QString("Two languages"));
        // On the open presentation.
        QVERIFY(p.click("Apply this look")); p.fade();
        p.picture("theme-apply");
        QVERIFY(p.click("To the chosen slide")); p.fade();
        QCOMPARE(d.slide(1).elements()[0].frame(), ProRect(120, 140, 1680, 500));
        QCOMPARE(d.slide(0).elements()[0].frame(), ProRect(160, 340, 1600, 300));
        QVERIFY(p.click("Evening", Qt::RightButton)); p.fade();
        QVERIFY(p.click("Duplicate")); p.fade();
        QCOMPARE(desk->current(), QString("Evening copy"));
        QVERIFY(p.click("Evening copy", Qt::RightButton)); p.fade();
        QVERIFY(p.click("Delete…")); p.fade();
        p.picture("theme-delete");
        QVERIFY(p.click("Move to Recycle Bin")); p.fade();
        QCOMPARE(desk->names(), QStringList{"Evening"});
        QCOMPARE(desk->current(), QString("Evening"));
        NO_COMPLAINTS(p);
    }
};
AMVON_TEST(ThemeTests)
#include "ThemeTests.moc"
