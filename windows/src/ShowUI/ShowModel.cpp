#include "ShowModel.h"
#include "AutoAdvance.h"
#include "Core/Desktop.h"
#include "LibraryModel.h"
#include "Render/ElementStyle.h"
#include "ShowKeys.h"
#include <QGuiApplication>
#include <QKeyEvent>
#include <QQmlEngine>
#include <QQuickItem>

namespace amvon {

static ShowModel *theOne = nullptr;

// MARK: Beginning
ShowModel::ShowModel(AppContext *c, QObject *parent) : QObject(parent), context(c), options(new OptionsModel(c, this)), questions(new Questions(c, this)), looks(new SlideLooks(c, options, this)), slides(new SlideList(c, looks, this)),
    selection(new SlideSelection(c->documents(), slides, this)), air(new OnAir(c, slides, options, this)), order(new SlideOrder(slides, selection, air, options, this)), changes(new SlideChanges(c, slides, selection, questions, this)),
    media(new SlideMedia(c, slides, changes, options, this)), drag(new SlideDrag(c, slides, selection, order, changes, media, this)), library(new LibraryModel(c, options, questions, slides, selection, air, this)),
    arrangements(new Arrangements(slides, air, questions, [this](const std::optional<QString> &id, PresentationDocument *d) { return library->setArrangement(id, d); }, this)), clock(new AutoAdvance(c, this))
{
    theOne = this;
    connect(c->documents(), &DocumentStore::currentChanged, this, [this] { open(context->documents()->current()); });
    connect(&c->workspace()->groupColors, &StoreBase::changed, this, &ShowModel::rebuild);
    connect(air, &OnAir::moved, selection, &SlideSelection::follow);
    connect(air, &OnAir::reveal, this, &ShowModel::revealRow);
    connect(selection, &SlideSelection::reveal, this, &ShowModel::revealRow);
    connect(selection, &SlideSelection::framed, this, [this] { side = Side::Slides; });
    connect(library, &LibraryModel::touched, this, [this] { side = Side::Sidebar; });
    connect(library, &LibraryModel::wantsKeys, this, &ShowModel::wantsKeys);
    connect(library, &LibraryModel::refreshed, looks, &SlideLooks::refresh);
    connect(this, &ShowModel::documentChanged, library, &LibraryModel::documentOpened);
    open(c->documents()->current());
}
ShowModel::~ShowModel()
{
    // The sidebar still asks for the others while it goes.
    delete library;
    if (theOne == this) theOne = nullptr;
}
ShowModel *ShowModel::instance() { return theOne; }
ShowModel *ShowModel::create(QQmlEngine *, QJSEngine *) { if (theOne) QQmlEngine::setObjectOwnership(theOne, QQmlEngine::CppOwnership); return theOne; }

// MARK: The presentation
void ShowModel::open(PresentationDocument *d)
{
    if (d && d == document()) return;
    for (const auto &c : std::as_const(links)) disconnect(c);
    links.clear();
    slides->setDocument(d);
    looks->setSlides({});
    setTyped({});
    selection->clear();
    if (d) {
        links << connect(d, &PresentationDocument::contentChanged, this, &ShowModel::rebuild) << connect(d, &PresentationDocument::arrangementChanged, this, &ShowModel::rebuild)
              << connect(d, &PresentationDocument::errorChanged, this, &ShowModel::problemChanged);
        rebuild();
    } else { air->follow(); emit slides->changed(); }
    emit documentChanged();
    emit problemChanged();
    // The place where the operator will most likely go on.
    if (const QString id = air->currentID(); d && !id.isEmpty()) { selection->choose(id); emit reveal(slides->rowOf(id), true); }
    else if (d && slides->count()) emit reveal(0, true);
}
void ShowModel::rebuild()
{
    if (!document()) return;
    slides->rebuild();
    selection->keep();
    library->follow(document());
    air->follow();
    looks->setSlides(slides->list());
    emit slides->changed();
}
void ShowModel::reloadFromDisk() { if (document() && !document()->reloadFromDisk()) questions->report(QStringLiteral("The file could not be read.")); }
void ShowModel::saveCopy()
{
    if (!document()) return;
    QString error;
    const QPointer<PresentationDocument> old = document();
    auto *copy = library->libraries->files.saveCopy(old, &error);
    if (!copy) { questions->report(error); return; }
    if (old && !old->error().isEmpty()) old->reloadFromDisk();
    context->documents()->setCurrent(copy);
    library->refresh();
}
static const UIRegistry::MenuItem *importer(AppContext *c) { for (const auto &i : c->ui()->menuItems()) if (i.title.startsWith(QStringLiteral("Import from ProPresenter"))) return &i; return nullptr; }
bool ShowModel::offersImport() const { return library->presentations().isEmpty() && library->libraries->all().size() < 2 && importer(context); }
void ShowModel::importLibrary() { if (const auto *i = importer(context); i && i->action) { const auto run = i->action; run(); } }

// MARK: Showing
bool ShowModel::show(const SlideEntry &e, std::optional<bool> asAnnouncement)
{
    auto *doc = document();
    if (!doc || !e.info->isEnabled) { desktop::beep(); return false; }
    const bool own = slides->announces(), on = asAnnouncement.value_or(own);
    const QString cue = e.cueID();
    const int position = e.position;
    library->runner->noteShown(on);
    // Recorders of timelines and macros listen to commands, and a click is one.
    if (on == own) emit context->commands()->performed(Command::slide(doc->path(), cue));
    return context->commands()->show(cue, doc, position, on);
}
void ShowModel::showSelected(std::optional<bool> asAnnouncement)
{
    if (const int r = selection->firstRow(); r >= 0) { show(slides->list()[r], asAnnouncement); return; }
    for (const auto &e : slides->list()) if (e.info->isEnabled) { show(e, asAnnouncement); return; }
}
void ShowModel::liveStep(int d) { context->commands()->run(d > 0 ? Command::nextSlide() : Command::previousSlide()); }
void ShowModel::step(int d)
{
    setTyped({});
    auto *doc = document();
    if (!doc || library->runner->isBetweenPresentations()) { liveStep(d); return; }
    const auto &a = context->live()->announcement(), &s = context->live()->slide();
    if (slides->announces()) { if (a && a->document == doc->path()) { library->runner->stepAnnouncement(doc, d); return; } }
    else if (s && s->document == doc->path()) { liveStep(d); return; }
    if (d <= 0) return;
    const auto &entries = slides->list();
    for (int i = selection->count() == 1 ? qMax(0, selection->firstRow()) : 0; i < entries.size(); ++i) if (entries[i].info->isEnabled) { showChosen(entries[i]); return; }
    liveStep(d);
}
bool ShowModel::press(const QString &key)
{
    const auto *now = slides->entry(air->currentID());
    const int here = now ? now->position : -1, group = now ? now->group.occurrence : -1;
    const SlideEntry *found = nullptr, *first = nullptr;
    for (const auto &e : slides->list()) if (e.info->hotKey == key && e.info->isEnabled) { if (!first) first = &e; if (e.position > here) { found = &e; break; } }
    if (!found) found = first;
    if (!found) {
        first = nullptr;
        QSet<int> seen;
        for (const auto &e : slides->list()) {
            if (e.group.key != key || !e.info->isEnabled || seen.contains(e.group.occurrence)) continue;
            seen.insert(e.group.occurrence);
            if (!first) first = &e;
            if (e.group.occurrence > group) { found = &e; break; }
        }
        if (!found) found = first;
    }
    if (!found) return false;
    setTyped({});
    showChosen(*found);
    return true;
}
void ShowModel::commitNumber()
{
    const int n = digits.toInt();
    setTyped({});
    if (n < 1 || n > slides->count()) { desktop::beep(); return; }
    showChosen(slides->list()[n - 1]);
}
void ShowModel::setTyped(const QString &t)
{
    if (t == digits) return;
    digits = t;
    slides->setTyped(t);
    emit typedChanged();
}
void ShowModel::clickRow(int row, int modifiers, int count)
{
    side = Side::Slides;
    const auto *e = slides->entry(slides->idAt(row));
    if (!e) { selection->clear(); takeKeys(); return; }
    const auto clicked = *e;
    isCalm = true;
    takeKeys();
    setTyped({});
    if (selection->click(clicked.id, Qt::KeyboardModifiers(modifiers), count) && count == (options->clickShows() ? 1 : 2)) show(clicked);
    isCalm = false;
}
void ShowModel::showRow(int row) { if (const auto *e = slides->entry(slides->idAt(row))) showChosen(*e); }
int ShowModel::currentRow() const { const QString id = air->currentID(); return id.isEmpty() ? selection->firstRow() : slides->rowOf(id); }

// MARK: Quick edit
bool ShowModel::canQuickEdit(const SlideEntry &e) const { return context->quickEdit && e.info->slide && !wordBoxes(*e.info->slide).isEmpty(); }
void ShowModel::quickEdit(const QString &id)
{
    const auto *e = id.isEmpty() ? nullptr : slides->entry(id);
    if (!e) e = slides->entry(slides->idAt(selection->firstRow()));
    if (!e) e = slides->entry(air->currentID());
    if (context->ui()->mode() != u"show" || !e || !canQuickEdit(*e)) { desktop::beep(); return; }
    const QString found = e->id;
    selection->select(found);
    emit quickWanted(slides->rowOf(found));
}
void ShowModel::openQuickEdit(int row, const QRectF &place, const QRectF &room) { if (const auto *e = slides->entry(slides->idAt(row)); e && document() && window && context->quickEdit) context->quickEdit(e->cueID(), document(), place, room, window); }

// MARK: The keyboard
bool ShowModel::hasFocus() const
{
    if (context->ui()->mode() != u"show") return false;
    for (const auto *w : {qobject_cast<QQuickWindow *>(QGuiApplication::focusWindow()), window.data()})
        if (const auto *i = w ? w->activeFocusItem() : nullptr; i && i->property("cursorPosition").isValid() && !i->property("readOnly").toBool()) return false;
    return true;
}
QString ShowModel::keyName(int key, quint32 scanCode, int modifiers) const
{
#ifdef Q_OS_MACOS
    scanCode = 0; // says nothing without the key's own number, which QML does not pass on
#endif
    const QKeyEvent e(QEvent::KeyPress, key, Qt::KeyboardModifiers(modifiers) & Qt::KeypadModifier, scanCode, 0, 0);
    return ShowKeys::name(KeyShortcut(e).keyCode);
}

} // namespace amvon
