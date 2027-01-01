#include "Module.h"
#include "AutoAdvance.h"
#include "Bench.h"
#include "Core/Desktop.h"
#include "Menus.h"
#include "ShowKeys.h"
#include <QGuiApplication>
#include <QQuickItem>
#include <QQuickWindow>

namespace amvon {

class ShowUI final : public FeatureModule {
public:
    void activate(AppContext *context) override;
    void finish() override { if (model) model->options->finish(); }
private:
    void addMenus(AppContext *context);
    std::unique_ptr<ShowModel> model;
    std::unique_ptr<Menus> menus;
    std::unique_ptr<ShowKeys> keys;
};
std::unique_ptr<FeatureModule> makeShowUI() { return std::make_unique<ShowUI>(); }

static QUrl page(const char *name) { return QUrl(QStringLiteral("qrc:/qt/qml/Amvon/ShowUI/%1.qml").arg(QLatin1String(name))); }

void ShowUI::activate(AppContext *context)
{
    model = std::make_unique<ShowModel>(context);
    menus = std::make_unique<Menus>(model.get());
    keys = std::make_unique<ShowKeys>(model.get());
    // Asked first of all, before the menus: a key of the slides goes before a shortcut without Ctrl.
    QObject::connect(model.get(), &ShowModel::windowChanged, keys.get(), [k = keys.get()] { qGuiApp->removeEventFilter(k); qGuiApp->installEventFilter(k); });
    if (qEnvironmentVariableIsSet("AMVON_BENCH")) QObject::connect(model.get(), &ShowModel::windowChanged, model.get(), [m = model.get()] { if (m->window) new Bench(m); }, Qt::SingleShotConnection);
    auto *ui = context->ui();
    ui->add("mode", QStringLiteral("show"), QStringLiteral("Show"), QStringLiteral("play.rectangle"), page("ShowMode"), 1);
    ui->add("sidebar", QStringLiteral("library"), QStringLiteral("Library"), QStringLiteral("books.vertical"), page("Sidebar"), 1);
    ui->add("preview", QStringLiteral("preview"), QStringLiteral("Preview"), QStringLiteral("display"), page("PreviewPanel"), 1);
    ui->add("tray", QStringLiteral("screen"), QStringLiteral("Screen"), QStringLiteral("display"), page("ScreenGlance"), 10);
    ui->add("settings", QStringLiteral("general"), QStringLiteral("General"), QStringLiteral("gearshape"), page("GeneralSettings"), 1);
    ui->add("settings", QStringLiteral("groups"), QStringLiteral("Groups"), QStringLiteral("square.grid.3x1.below.line.grid.1x2"), page("GroupSettings"), 2);
    ui->add("settings", QStringLiteral("labels"), QStringLiteral("Slide labels"), QStringLiteral("tag"), page("LabelSettings"), 3);
    addMenus(context);
}

/// What has the keyboard undoes its own work, for example a canvas on which something is drawn.
static bool undoesItself()
{
    const auto *w = qobject_cast<QQuickWindow *>(QGuiApplication::focusWindow());
    const auto *i = w ? w->activeFocusItem() : nullptr;
    return i && i->property("editor").isValid();
}

void ShowUI::addMenus(AppContext *context)
{
    auto *ui = context->ui();
    auto *m = model.get();
    auto *lib = m->library;
    auto *run = context->commands();
    const QString file = QStringLiteral("File"), edit = QStringLiteral("Edit"), slides = QStringLiteral("Presentation"), view = QStringLiteral("View"), actions = QStringLiteral("Actions");
    // Acts on the open presentation.
    auto open = [m](std::function<void(const QString &)> f) { return [m, f] { if (m->document()) f(m->document()->path()); }; };
    auto isOpen = [m] { return m->document() != nullptr; };
    // Acts on the selected slides, but only while the operator works with slides: not while typing and not in another mode.
    auto chosen = [m](std::function<void(const Cues &)> f) { return [m, f] { f(m->selection->targets()); }; };
    auto hasChosen = [m] { return m->hasFocus() && m->selection->count() > 0; };
    auto isShow = [ui] { return ui->mode() == u"show"; };

    ui->addMenu(file, QStringLiteral("New presentation…"), "Ctrl+N", [lib] { lib->libraries->newPresentation(); });
    ui->addMenu(file, QStringLiteral("New playlist…"), "Ctrl+Shift+N", [lib] { lib->plans->ask(); });
    ui->addMenu(file, QStringLiteral("New library…"), {}, [lib] { lib->libraries->newLibrary(); });
    ui->addMenu(file, QStringLiteral("Add library folder…"), {}, [lib] { lib->libraries->addFolder(); });
    ui->addMenu(file, QStringLiteral("-"), {}, {});
    ui->addMenu(file, QStringLiteral("Rename presentation…"), {}, open([lib](const QString &p) { lib->libraries->rename(p); }), isOpen);
    ui->addMenu(file, QStringLiteral("Duplicate presentation"), {}, open([lib](const QString &p) { lib->libraries->duplicate({p}); }), isOpen);
    ui->addMenu(file, QStringLiteral("Save a copy"), "Ctrl+Shift+S", open([m](const QString &) { m->saveCopy(); }), isOpen);
    ui->addMenu(file, desktop::revealTitle(), {}, open([](const QString &p) { desktop::reveal({p}); }), isOpen);
    ui->addMenu(file, QStringLiteral("Move presentation to Recycle Bin…"), {}, open([lib](const QString &p) { lib->libraries->trash({p}); }), isOpen);
    ui->addMenu(file, QStringLiteral("-"), {}, {});

    auto *docs = context->documents();
    auto *undo = context->undo();
    ui->addMenu(edit, QStringLiteral("Undo"), "Ctrl+Z", [undo, docs] { undo->undo(docs->current()); }, [undo, docs] { return undo->canUndo(docs->current()) && !undoesItself(); });
    ui->addMenu(edit, QStringLiteral("Redo"), "Ctrl+Y", [undo, docs] { undo->redo(docs->current()); }, [undo, docs] { return undo->canRedo(docs->current()) && !undoesItself(); });
    ui->addMenu(edit, QStringLiteral("-"), {}, {});
    // The keys of these four are taken by the slides themselves, by the field that is typed in, or by the canvas of the editor.
    ui->addMenu(edit, QStringLiteral("Cut slides"), {}, [m] { m->order->cut(m->selection->targets()); }, [m, isShow] { return isShow() && m->selection->count() > 0; });
    ui->addMenu(edit, QStringLiteral("Copy slides"), {}, [m] { m->order->copy(m->selection->targets()); }, [m, isShow] { return isShow() && m->selection->count() > 0; });
    ui->addMenu(edit, QStringLiteral("Paste slides"), {}, [m] { m->order->paste(); }, [m, isShow] { return isShow() && m->order->canPaste(); });
    ui->addMenu(edit, QStringLiteral("Select all slides"), {}, [m] { m->selection->selectAll(); }, [m, isShow] { return isShow() && m->slides->count() > 0; });
    ui->addMenu(edit, QStringLiteral("-"), {}, {});
    ui->addMenu(edit, QStringLiteral("Find songs and words"), "Ctrl+F", [ui, lib] {
        if (const auto find = ui->finders.value(ui->mode())) { find(); return; }
        ui->setMode(QStringLiteral("show"));
        emit lib->focusSearch();
    });
    ui->addMenu(edit, QStringLiteral("Filter library by name"), "Ctrl+Shift+F", [ui, lib] {
        ui->setMode(QStringLiteral("show"));
        lib->search->setQuery({});
        emit lib->focusFilter();
    }, [lib] { return lib->library() != nullptr; });

    ui->addMenu(slides, QStringLiteral("Next slide"), "Ctrl+Right", [ui, m, run] { if (ui->mode() == u"bible") run->run(Command::nextSlide()); else m->step(1); });
    ui->addMenu(slides, QStringLiteral("Previous slide"), "Ctrl+Left", [ui, m, run] { if (ui->mode() == u"bible") run->run(Command::previousSlide()); else m->step(-1); });
    ui->addMenu(slides, QStringLiteral("Show selected slide"), "Ctrl+Return", [m] { m->showSelected(); }, [m] { return m->hasFocus() && m->slides->count() > 0; });
    ui->addMenu(slides, QStringLiteral("Show selected slide as announcement"), "Ctrl+Shift+Return", [m] { m->showSelected(true); }, [m] { return m->hasFocus() && m->slides->count() > 0; });
    ui->addMenu(slides, QStringLiteral("Switch between main slides and announcements"), "Ctrl+Shift+O", open([m, lib](const QString &p) { lib->setAnnouncement(!m->slides->announces(), {p}); }), [ui, isOpen] { return isOpen() && ui->mode() != u"bible"; });
    ui->addMenu(slides, QStringLiteral("-"), {}, {});
    ui->addMenu(slides, QStringLiteral("Quick edit"), "Ctrl+E", [m] { m->quickEdit(); }, [m, isShow] { return isShow() && m->context->quickEdit && m->currentRow() >= 0; });
    ui->addMenu(slides, QStringLiteral("Add slide"), "Ctrl+Shift+Insert", [m] { m->order->addSlide(); }, [ui, isShow, isOpen] { return isOpen() && (isShow() || ui->mode() == u"edit"); });
    ui->addMenu(slides, QStringLiteral("Duplicate slides"), "Ctrl+D", chosen([m](const Cues &c) { m->order->duplicate(c); }), hasChosen);
    ui->addMenu(slides, QStringLiteral("Enable or disable slides"), "Ctrl+Shift+U", chosen([m](const Cues &c) { m->changes->toggleEnabled(c); }), hasChosen);
    ui->addMenu(slides, QStringLiteral("Delete slides"), {}, chosen([m](const Cues &c) { m->order->remove(c); }), hasChosen);
    ui->addMenu(slides, QStringLiteral("-"), {}, {});
    ui->addMenu(slides, QStringLiteral("Edit arrangements"), "Ctrl+R", [ui, m] { ui->setMode(QStringLiteral("show")); m->arrangements->setOpen(!m->arrangements->isOpen()); }, isOpen);
    ui->addMenu(slides, QStringLiteral("Auto-advance…"), {}, open([m](const QString &) { m->questions->present(Sheet::advance(m->selection->targets())); }), isOpen);
    ui->addMenu(slides, QStringLiteral("Pause or resume auto-advance"), {}, [a = m->clock] { a->setPaused(!a->isPaused()); }, [a = m->clock] { return a->isPaused() || a->isRunning(); });

    using Style = ShowOptions::Style;
    auto style = [m](Style s) { return [m, s] { m->options->change([s](ShowOptions &o) { o.style = s; }); }; };
    ui->addMenu(view, QStringLiteral("Slides as grid"), "Alt+1", style(Style::Grid), isShow);
    ui->addMenu(view, QStringLiteral("Slides as list"), "Alt+2", style(Style::List), isShow);
    ui->addMenu(view, QStringLiteral("Slides as text"), "Alt+3", style(Style::Text), isShow);
    ui->addMenu(view, QStringLiteral("Larger slides"), "Ctrl+=", [m] { m->options->setSize(m->options->size() * 1.2); }, isShow);
    ui->addMenu(view, QStringLiteral("Smaller slides"), "Ctrl+-", [m] { m->options->setSize(m->options->size() / 1.2); }, isShow);

    ui->addMenu(actions, QStringLiteral("Clear everything"), "F1", [run] { run->run(Command::clearAll()); });
    for (const auto &t : ClearTarget::all()) ui->addMenu(actions, QStringLiteral("Clear %1").arg(t.title.toLower()), t.key ? KeyShortcut::parse(QStringLiteral("F%1").arg(t.key)) : KeyShortcut(), [run, l = t.layer] { run->run(Command::clear(l)); });
}

} // namespace amvon
