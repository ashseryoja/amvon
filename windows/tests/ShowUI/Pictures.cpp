#include "Desk.h"
#include "ShowUI/Menus.h"

using namespace amvon;
using namespace amvon::tests;

/// Draws every page with neutral content for looking at it. Runs only when AMVON_SHOTS names a folder outside the repository.
class Pictures : public QObject {
    Q_OBJECT
    const QString out = qEnvironmentVariable("AMVON_SHOTS");
    std::unique_ptr<Desk> d;
    ShowModel *m = nullptr;
    static Library home(const Workspace &ws) { for (const auto &l : ws.libraries()) if (l.name != u"Evening") return l; return {}; }
    Desk &desk(const QByteArray &page, const QSize &size)
    {
        d.reset();
        d = std::make_unique<Desk>(page, size, [](AppContext &c) { fill(c); });
        m = d->m;
        m->library->open(home(d->p.ws).path + "/Morning river.pro");
        m->library->setSource(LibraryModel::Source::playlist(d->p.ws.playlists.items()[0].id));
        ready();
        return *d;
    }
    void ready() { d->settle(20); [&] { QTRY_VERIFY(!m->looks->isBusy() && !m->library->isBusy()); }(); d->fade(); }
    void shot(const QString &name) { ready(); for (int i = 0; i < (d->part("PreviewPanel") ? 50 : 8); ++i) d->settle(12); d->draw().save(out + u'/' + name + ".png"); for (const auto &w : std::as_const(d->warnings)) qWarning("%s: %s", qPrintable(name), qPrintable(w)); d->warnings.clear(); }
    void size(int w, int h) { d->window.setGeometry(0, 0, w, h); d->window.contentItem()->setSize({qreal(w), qreal(h)}); qobject_cast<QQuickItem *>(d->view.get())->setSize({qreal(w), qreal(h)}); }
    void show(int row) { m->rebuild(); const auto e = m->slides->list()[row]; m->show(e); }
private slots:
    void initTestCase() { if (out.isEmpty()) QSKIP("AMVON_SHOTS is not set"); }
    void cleanup() { d.reset(); }
    void grid()
    {
        desk(Desk::whole(), {1440, 860});
        shot("grid");
        show(2);
        m->selection->set({m->slides->idAt(4), m->slides->idAt(5)});
        d->p.live.setAudienceEnabled(true);
        m->setTyped("7");
        shot("grid-live");
        m->options->setSize(150);
        shot("grid-small");
        m->options->setSize(340);
        size(1100, 700);
        shot("grid-large");
    }
    void otherStyles()
    {
        desk(Desk::whole(), {1440, 860});
        m->options->setStyle("list");
        show(1);
        shot("list");
        m->options->setStyle("text");
        shot("text");
        const auto &list = d->p.ws.playlists.items()[0];
        m->library->open(list.items[1], list.id);
        size(1240, 700);
        shot("elsewhere");
    }
    void arrangements()
    {
        desk(Desk::whole(), {1440, 860});
        m->arrangements->use(m->document()->content().arrangements[1].id());
        m->arrangements->setOpen(true);
        shot("arrangements");
        m->arrangements->use(std::nullopt);
        shot("arrangements-none");
    }
    void sides()
    {
        desk(Desk::panel("Sidebar { anchors.fill: parent }"), {300, 860});
        auto *lib = m->library;
        lib->setSource(LibraryModel::Source::library(home(d->p.ws).path));
        shot("side-library");
        lib->setFilter("ri");
        shot("side-filter");
        lib->setFilter("zzz");
        shot("side-filter-none");
        lib->setFilter({});
        lib->search->setQuery("the");
        QTRY_VERIFY(!lib->search->hits().isEmpty());
        shot("side-search");
        lib->search->setQuery("zzz");
        size(300, 500);
        QTest::qWait(300);
        shot("side-search-none");
        lib->search->setQuery({});
        size(300, 860);
        lib->setSource(LibraryModel::Source::playlist(lib->plans->add("Empty plan")));
        shot("side-empty");
    }
    void troubleAndNothing()
    {
        desk(Desk::panel("ShowMode { anchors.fill: parent }"), {900, 420});
        auto *doc = m->document();
        m->changes->setEnabled(false, {doc->content().cues[1].id()});
        auto o = doc->content();
        o.setName("x");
        QVERIFY(save(o, doc->path()));
        { QFile f(doc->path()); QVERIFY(f.open(QIODevice::ReadWrite)); f.setFileTime(QDateTime::currentDateTime().addSecs(9), QFileDevice::FileModificationTime); }
        doc->save();
        shot("problem");
        d->p.context.documents()->setCurrent(nullptr);
        shot("nothing");
        size(900, 520);
        m->library->open(home(d->p.ws).path + "/Harbour lights.pro");
        m->changes->setAdvance(8, std::nullopt, true);
        show(0);
        shot("advance");
    }
    void sheets()
    {
        desk(Desk::panel("Sidebar { width: 280; height: parent.height }"), {620, 560});
        const auto list = d->p.ws.playlists.items()[0].id;
        const QList<std::pair<QString, Sheet>> all{{"name", Sheet::ask("Rename presentation", "Morning river", "Rename", {})},
            {"confirm", Sheet::sure(QStringLiteral("Move “Morning river” to the Recycle Bin?"), "It is on air now. You can put it back from the Recycle Bin. Playlists that use it will show a missing file.", "Move to Recycle Bin", {})},
            {"advance", Sheet::advance(m->selection->targets())}, {"advance-one", Sheet::advance({m->document()->content().cues[0].id()})}, {"new", Sheet::newPresentation()}, {"key", Sheet::hotKey("Hot key", 17, {})}, {"pick", Sheet::pick(list)}};
        for (const auto &[n, s] : all) { m->questions->present(s); QTest::qWait(200); shot("sheet-" + n); m->questions->dismiss(); d->fade(); }
    }
    void settingsPages()
    {
        desk(Desk::panel("GeneralSettings { x: 24; y: 24; width: parent.width - 48 }"), {640, 640});
        shot("settings-general");
        d->show(Desk::panel("GroupSettings { x: 24; y: 24; width: parent.width - 48 }"));
        shot("settings-groups");
        size(640, 400);
        d->show(Desk::panel("LabelSettings { x: 24; y: 24; width: parent.width - 48 }"));
        shot("settings-labels");
    }
    /// Every menu, opened as the pages open it.
    void menus()
    {
        desk("Item { MenuTree { id: tree; objectName: \"tree\" } function open(name, what) { tree.show(name, what); tree.x = 20; tree.y = 20 } function look(i) { const t = tree.itemAt(i); tree.currentIndex = i; t.subMenu.open() } }", {760, 900});
        auto *lib = m->library;
        const auto open = [&](const QString &name, const QVariant &what) { QMetaObject::invokeMethod(d->view.get(), "open", Q_ARG(QVariant, name), Q_ARG(QVariant, what)); d->fade(); };
        for (const auto &[name, what] : QList<std::pair<QString, QVariant>>{{"slide", m->slides->idAt(0)}, {"board", {}}, {"advance", {}}, {"view", {}}, {"layer", {}}, {"arrangement", {}}, {"arrangementActions", {}}, {"chip", 1}, {"screens", {}}, {"addLibrary", {}},
                {"addToPlaylist", {}}, {"source", 1}, {"source", 4}, {"row", 0}, {"row", 2}, {"row", 4}}) {
            open(name, what);
            shot("menu-" + name + (what.typeId() == QMetaType::Int ? QString::number(what.toInt()) : QString()));
            if (name == u"slide")
                for (const auto &[title, file] : {std::pair{"Group", "group"}, {"Label", "label"}, {"Transition", "transition-of-slide"}, {"Picture", "picture"}, {"Add action", "action"}, {"Actions on this slide", "actions"}}) {
                    const auto rows = Menus::create(nullptr, nullptr)->build(name, what);
                    for (int i = 0; i < rows.size(); ++i) if (rows[i].title == QLatin1String(title)) { QMetaObject::invokeMethod(d->view.get(), "look", Q_ARG(QVariant, i)); d->fade(); shot(QStringLiteral("menu-slide-") + file); break; }
                }
        }
        lib->setSource(LibraryModel::Source::library(home(d->p.ws).path));
        open("row", 0);
        shot("menu-row-library");
    }
};
AMVON_TEST(Pictures)
#include "Pictures.moc"
