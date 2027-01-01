#pragma once
#include "Options.h"
#include "Render/Fields.h"
#include "RowSelection.h"
#include "Rows.h"
#include "Sheet.h"
#include "SlideInfo.h"
#include <QPointer>
#include <QQuickWindow>
#include <QThreadPool>
#include <atomic>

namespace amvon {

class AutoAdvance;
class LibraryModel;
class ShowModel;

/// The slides of the open presentation in running order, for the grid, the list and the text view. Whatever changes touches only the rows it concerns.
class SlideList : public RowModel<SlideEntry> {
    Q_OBJECT
    QML_ANONYMOUS
public:
    enum Role { KeyRole = Qt::UserRole, NumberRole, PictureRole, SymbolRole, CountingRole, GroupNameRole, GroupColorRole, OpensRole, ClosesRole, LabelRole, LabelColorRole, HotKeyRole, EnabledRole, SignsRole, WordsRole,
                SelectedRole, LiveRole, AnnouncedRole, TypedRole, MarkRole, SpokenRole, ShapeRole };
    explicit SlideList(ShowModel *m);
    QVariant data(const QModelIndex &i, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    void setEntries(const QList<SlideEntry> &next);
    int rowOf(const QString &id) const { return places.value(id, -1); }
    void touchRow(int row, const QList<int> &roles) { touch(row, roles); }
    void touchID(const QString &id, const QList<int> &roles) { if (!id.isEmpty()) touch(rowOf(id), roles); }
    void touchAll(const QList<int> &roles) { if (!rows.isEmpty()) emit dataChanged(index(0), index(int(rows.size()) - 1), roles); }
private:
    ShowModel *model;
    QHash<QString, int> places;
};

/// State of the main view: what is open, what is selected, what is on air, and everything the operator can do with slides. In QML: `Show`.
class ShowModel : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Show)
    QML_SINGLETON
    Q_PROPERTY(amvon::SlideList *slides READ slides CONSTANT)
    Q_PROPERTY(bool isOpen READ isOpen NOTIFY documentChanged)
    Q_PROPERTY(QString title READ title NOTIFY documentChanged)
    Q_PROPERTY(int count READ count NOTIFY entriesChanged)
    /// Width by height of the highest slide: all cells of the grid are as high as this one.
    Q_PROPERTY(qreal aspect READ aspect NOTIFY entriesChanged)
    Q_PROPERTY(bool announces READ announces NOTIFY entriesChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY problemChanged)
    Q_PROPERTY(QString liveElsewhere READ liveElsewhereName NOTIFY liveElsewhereChanged)
    Q_PROPERTY(int selectionCount READ selectionCount NOTIFY selectionChanged)
    Q_PROPERTY(QString typed READ typed NOTIFY typedChanged)
    Q_PROPERTY(QString advance READ advanceSummary NOTIFY entriesChanged)
    // Options
    Q_PROPERTY(QString style READ style WRITE setStyle NOTIFY optionsChanged)
    Q_PROPERTY(qreal size READ size WRITE setSize NOTIFY optionsChanged)
    Q_PROPERTY(bool usesTheme READ usesTheme WRITE setUsesTheme NOTIFY optionsChanged)
    Q_PROPERTY(bool showsMedia READ showsMedia WRITE setShowsMedia NOTIFY optionsChanged)
    Q_PROPERTY(bool clickShows READ clickShows WRITE setClickShows NOTIFY optionsChanged)
    Q_PROPERTY(bool continuesPlaylist READ continuesPlaylist WRITE setContinuesPlaylist NOTIFY optionsChanged)
    Q_PROPERTY(bool updatesLive READ updatesLive WRITE setUpdatesLive NOTIFY optionsChanged)
    Q_PROPERTY(QSizeF slideSize READ slideSize WRITE setSlideSize NOTIFY optionsChanged)
    /// Between slides: {kind, duration}, as `TransitionFields` takes it.
    Q_PROPERTY(QVariantMap transition READ transition WRITE setTransition NOTIFY optionsChanged)
    Q_PROPERTY(qreal sourcesHeight READ sourcesHeight WRITE setSourcesHeight NOTIFY optionsChanged)
    // Preview
    /// [{id, name, aspect}] of the audience screens, and the one the operator looks at.
    Q_PROPERTY(QVariantList screens READ screenList NOTIFY screensChanged)
    Q_PROPERTY(QVariantMap screen READ screen NOTIFY screensChanged)
    // Arrangements
    Q_PROPERTY(bool showsArrangements READ showsArrangements WRITE setShowsArrangements NOTIFY showsArrangementsChanged)
    Q_PROPERTY(bool isArranged READ isArranged NOTIFY entriesChanged)
    Q_PROPERTY(QString arrangement READ arrangementName NOTIFY entriesChanged)
    /// [{name, color, missing, playing}] in the order they are played, and [{name, color}] of all groups.
    Q_PROPERTY(QVariantList order READ orderChips NOTIFY orderChanged)
    Q_PROPERTY(QVariantList groups READ groupChips NOTIFY entriesChanged)
    Q_PROPERTY(QVariantMap sheet READ sheetMap NOTIFY sheetChanged)
    Q_PROPERTY(bool canQuickEdit READ hasQuickEdit CONSTANT)
    Q_PROPERTY(amvon::LibraryModel *library READ library CONSTANT)
    Q_PROPERTY(amvon::AutoAdvance *clock READ clock CONSTANT)
public:
    /// Where a drop would land.
    struct Mark {
        enum Place { None, Before, After, Onto };
        Place place = None;
        QString id;
        bool operator==(const Mark &) const = default;
    };
    explicit ShowModel(AppContext *c, QObject *parent = nullptr);
    ~ShowModel() override;
    static ShowModel *create(QQmlEngine *, QJSEngine *);
    static ShowModel *instance();

    AppContext *const context;
    LibraryModel *library() const { return lib; }
    AutoAdvance *clock() const { return moving; }
    void setAdvance(AutoAdvance *a) { moving = a; }
    SlideList *slides() const { return list; }
    PresentationDocument *document() const { return doc; }
    const QList<SlideEntry> &entries() const { return list->list(); }
    const SlideEntry *entry(const QString &id) const;
    std::optional<SlideFacts> facts(const SlideEntry &e) const { const auto i = known.constFind(e.info->key); return i == known.constEnd() ? std::nullopt : std::optional(i->facts); }
    static QList<SlideEntry> makeEntries(const ProPresentation &p, const std::optional<QString> &arrangement, const QHash<QString, QString> &keys, QHash<QString, std::shared_ptr<const SlideInfo>> &cache);

    bool isOpen() const { return doc; }
    QString title() const { return doc ? doc->name() : QString(); }
    int count() const { return int(entries().size()); }
    qreal aspect() const { return tallest; }
    /// The slides of the open presentation go to the announcements layer.
    bool announces() const { return doc && doc->isAnnouncement(); }
    const QString &problem() const { return trouble; }

    // On air
    const QString &liveID() const { return live; }
    const QString &announcedID() const { return announced; }
    /// The slide on air on the layer this presentation belongs to.
    QString currentID() const { return announces() ? (announced.isEmpty() ? live : announced) : live.isEmpty() ? announced : live; }
    /// The presentation on air when it is not the one being looked at.
    const QString &liveElsewhere() const { return elsewhere; }
    QString liveElsewhereName() const;
    /// The presentation on the announcements layer, open or not.
    const QString &announcedPath() const { return announcedFile; }
    Q_INVOKABLE void goToLive();

    // Options
    const ShowOptions &options() const { return store.items().first(); }
    template<class F> void setOptions(F change) { auto o = options(); change(o); putOptions(o); }
    QString style() const { return json::name(options().style); }
    void setStyle(const QString &s) { if (const auto v = json::named<ShowOptions::Style>(s)) setOptions([&](auto &o) { o.style = *v; }); }
    qreal size() const { return options().size; }
    void setSize(qreal v) { setOptions([&](auto &o) { o.size = qBound(ShowOptions::smallest, double(v), ShowOptions::biggest); }); }
    bool usesTheme() const { return options().usesTheme; }
    void setUsesTheme(bool v) { setOptions([&](auto &o) { o.usesTheme = v; }); }
    bool showsMedia() const { return options().showsMedia; }
    void setShowsMedia(bool v) { setOptions([&](auto &o) { o.showsMedia = v; }); }
    bool clickShows() const { return options().clickShows; }
    void setClickShows(bool v) { setOptions([&](auto &o) { o.clickShows = v; }); }
    bool continuesPlaylist() const { return options().continuesPlaylist; }
    void setContinuesPlaylist(bool v) { setOptions([&](auto &o) { o.continuesPlaylist = v; }); }
    bool updatesLive() const { return options().updatesLive; }
    void setUpdatesLive(bool v) { setOptions([&](auto &o) { o.updatesLive = v; }); }
    QSizeF slideSize() const { return options().slideSize.size(); }
    void setSlideSize(const QSizeF &s) { setOptions([&](auto &o) { o.slideSize = {s.width(), s.height()}; }); }
    QVariantMap transition() const { return transitions::map(options().transition); }
    void setTransition(const QVariantMap &v) { setOptions([&](auto &o) { o.transition = transitions::read(v, o.transition); }); }
    qreal sourcesHeight() const { return options().sourcesHeight; }
    void setSourcesHeight(qreal v) { setOptions([&](auto &o) { o.sourcesHeight = v; }); }

    /// The audience screen whose picture and theme the operator looks at.
    std::optional<QUuid> previewScreen() const;
    QVariantList screenList() const;
    QVariantMap screen() const;
    const std::optional<ThemeLook> &theme() const { return style_; }
    const std::optional<ThemeLook> &lookOf(const SlideInfo &i) const { return i.fits && verses ? verses : style_; }

    // Showing
    /// The slide goes to the layer its presentation belongs to; `asAnnouncement` decides otherwise for this once.
    bool show(const SlideEntry &e, std::optional<bool> asAnnouncement = {});
    void showSelected(std::optional<bool> asAnnouncement = {});
    /// Space and arrows. They follow the operator: a newly opened presentation starts, instead of the old one going on.
    void step(int d);
    /// A letter or digit key: slides with that key first, then groups, each time the next one after the current place.
    bool press(const QString &key);
    void type(const QString &digit);
    void untype();
    void commitNumber();
    const QString &typed() const { return digits; }
    void setTyped(const QString &t);

    // Selecting
    const Cues &selection() const { return rows.ids; }
    void setSelection(const Cues &ids) { auto r = rows; r.ids = ids; setRows(r); }
    int selectionCount() const { return int(rows.ids.size()); }
    void select(const QString &id);
    void click(const QString &id, Qt::KeyboardModifiers m, int count = 1);
    void selectGroup(const SlideEntry &e);
    void selectAll();
    /// Slides a menu or command acts on: the selection when it holds the clicked slide, otherwise only that slide.
    Cues targets(const QString &id = {}) const;
    /// Selects slides by cue, after a change that made or moved them.
    void selectCues(const QStringList &ids);
    /// Where the operator clicked last: Delete is meant for what is chosen there.
    enum class Side { Slides, Sidebar };
    Side side = Side::Slides;
    /// Gives the keyboard back to the slides, for example after a search.
    void takeKeys() { emit wantsKeys(); }
    /// False while text is being typed or another mode is in front.
    bool hasFocus() const;
    QPointer<QQuickWindow> window;

    // The page, by rows
    Q_INVOKABLE void clickRow(int row, int modifiers, int count);
    Q_INVOKABLE void showRow(int row);
    Q_INVOKABLE void clearSelection();
    /// Selects what a frame drawn over the slides touches, added to what was selected before with Ctrl or Shift.
    void frame(const QList<int> &rows, bool adding);
    /// The slides stand in `columns`, one every `pitch`, each as big as `cell`.
    Q_INVOKABLE void frame(const QRectF &r, int columns, const QSizeF &pitch, const QSizeF &cell, bool adding);
    Q_INVOKABLE void beginFrame() { beforeFrame = rows.ids; }
    // Dragging, see Dragging.cpp
    Q_INVOKABLE void dragRow(int row, QQuickItem *from);
    /// Shows where a drop would land. `row` −1: nowhere.
    Q_INVOKABLE void hold(int row, int place);
    Q_INVOKABLE void dropSlides(bool copying);
    Q_INVOKABLE void dropThings(int row);
    Q_INVOKABLE int currentRow() const;
    Q_INVOKABLE QString idAt(int row) const { return row >= 0 && row < count() ? entries()[row].id : QString(); }
    /// Width by height of its picture.
    Q_INVOKABLE qreal shapeOf(int row) const { return list->data(list->index(row), SlideList::ShapeRole).toReal(); }
    /// The letter or digit of a key as slides use it, empty for others.
    Q_INVOKABLE QString keyName(int key, quint32 scanCode, int modifiers) const;
    Q_INVOKABLE void addSlideAtEnd() { addSlide(); }
    /// Lines the longest slide needs in the text view.
    Q_INVOKABLE int mostLines(qreal width, const QFont &font) const;
    Q_INVOKABLE void setWindow(QQuickWindow *w) { window = w; emit windowChanged(); }
    /// Everything that can be opened from here is there: a new workspace offers to bring songs over.
    Q_INVOKABLE bool offersImport() const;
    Q_INVOKABLE void importLibrary();

    /// Opens the small window over a slide in which its words are fixed: the given slide, the first selected one or the one on air. Nothing is shown on a screen by this.
    void quickEdit(const QString &id = {});
    bool canQuickEdit(const SlideEntry &e) const;
    bool hasQuickEdit() const { return bool(context->quickEdit); }
    /// The slide stands still at `place` in the window.
    Q_INVOKABLE void openQuickEdit(int row, const QRectF &place, const QRectF &room);

    // Changing the running order
    void edit(const QString &name, const std::function<void(ProPresentation &)> &f) { if (doc) doc->edit(name, f); }
    void addSlide(const QString &after = {});
    void remove(const Cues &ids);
    void duplicate(const Cues &ids);
    void copy(const Cues &ids);
    void cut(const Cues &ids) { copy(ids); remove(ids); }
    bool canPaste() const;
    void paste(const QString &after = {});
    /// Behind the last slide, for a presentation chosen in a list.
    void pasteAtEnd();
    /// Drops dragged slides next to another one. Complete groups dropped at the edge of a group stay groups.
    void drop(const Cues &ids, const Mark &at, bool copying);
    Cues dragged;
    const Mark &mark() const { return target; }
    void setMark(const Mark &m);
    std::unique_ptr<QMimeData> dragData(const Cues &ids) const;

    // Changing slides
    void setEnabled(bool on, const Cues &ids);
    void toggleEnabled(const Cues &ids);
    void setLabel(const std::optional<ProLabel> &l, const Cues &ids);
    void setHotKey(std::optional<int> k, const Cues &ids);
    void setTransition(const std::optional<Transition> &t, const Cues &ids);
    void assign(const Cues &ids, const NamedColor &kind);
    /// The slide and all that follow it: a song is grouped from the top down, each choice reaching to the end until the next one. In an arrangement only to the end of the slide's group, because the groups behind it may play earlier as well.
    Cues following(const QString &id) const;
    /// Only the first slide stays selected, so that the next click on a slide further down starts anew.
    void assignFrom(const QString &id, const NamedColor &kind);
    /// Seconds on each slide, for some slides or for all; with `loop` the last slide leads back to the first.
    void setAdvance(std::optional<double> seconds, const std::optional<Cues> &ids, bool loop);
    QString advanceSummary() const;
    /// {seconds, loop, count} the sheet starts with.
    Q_INVOKABLE QVariantMap advanceStart() const;
    Q_INVOKABLE void applyAdvance(double seconds, bool all, bool loop, bool off);
    void add(const QList<ProAction> &actions, const Cues &ids);
    void add(const Command &command, const Cues &ids);
    void removeAction(const QString &id, const QString &cue);
    void removeActions(const Cues &ids);
    void toggleAction(const QString &id, const QString &cue);
    /// The first picture, video or sound of each kind that these slides bring along, with the settings that count: those of the bin, if the file is in it.
    QList<MediaItem> media(const Cues &ids) const;
    /// Size and end of the media of one kind on these slides. The bin has the last word on its files, so it changes with them, as one step of undo; and so does what is on air.
    void changeMedia(MediaItem::Kind kind, const Cues &ids, const std::function<void(MediaItem &)> &f);
    std::optional<MediaItem> binItem(const QString &path) const;
    /// True when something in the bin changed.
    bool changeBin(const QSet<QString> &paths, const std::function<void(MediaItem &)> &f);
    /// Pictures, videos and sounds. Several files go to the following slides, one each.
    bool attach(const QList<MediaItem> &items, const QString &id);
    void chooseMedia(const Cues &ids);

    // Arrangements
    std::optional<QString> arrangementID() const;
    bool isArranged() const { return bool(arrangementID()); }
    QString arrangementName() const;
    QVariantList orderChips() const;
    QVariantList groupChips() const;
    bool showsArrangements() const { return arranging; }
    void setShowsArrangements(bool v) { if (v == arranging) return; arranging = v; emit showsArrangementsChanged(); }
    void useArrangement(const std::optional<QString> &id);
    void newArrangement(const QString &name);
    void duplicateArrangement(const QString &name);
    void deleteArrangement();
    Q_INVOKABLE void askForArrangement();
    /// Changes the arrangement in use. Positions count the groups as shown.
    void editArrangement(const QString &name, const std::function<void(QStringList &)> &f);
    void removeFromArrangement(int occurrence);
    // The chips, by their place in the row
    Q_INVOKABLE void removeChip(int at);
    Q_INVOKABLE void moveChip(int from, int before);
    Q_INVOKABLE void repeatChip(int at);
    Q_INVOKABLE void addChip(int group);

    // Trouble with the file
    Q_INVOKABLE void reloadFromDisk();
    /// Writes what is open now to a new file next to the old one, and returns to the version on disk for the old one.
    Q_INVOKABLE void saveCopy();
    void report(const QString &error);

    // Questions
    void present(const Sheet &s);
    const Sheet &sheet() const { return question; }
    QVariantMap sheetMap() const;
    /// The button of the sheet: a name, a key, or nothing.
    Q_INVOKABLE void answer(const QVariant &value = {});
    Q_INVOKABLE void dismiss();

    /// Called by the library when names or files on disk changed.
    void refreshTheme();
    /// While another program was in front, files of slides may have been moved away or brought back.
    void lookAtFiles();
    void rebuild();
    void reconcile(PresentationDocument *d);
    /// True while facts are being worked out: for tests and measurements.
    bool isBusy() const { return pool.activeThreadCount() > 0 || running; }
    void finish() { store.flush(); }
signals:
    void windowChanged();
    void documentChanged();
    void entriesChanged();
    void problemChanged();
    void liveElsewhereChanged();
    void announcedPathChanged();
    void liveChanged();
    void selectionChanged();
    void typedChanged();
    void optionsChanged();
    void screensChanged();
    void showsArrangementsChanged();
    void orderChanged();
    void sheetChanged();
    /// Scroll so that this row can be seen. `start`: a presentation was opened, so nothing has to glide.
    void reveal(int row, bool start);
    void wantsKeys();
    void quickWanted(int row);
private:
    struct Known { size_t key = 0; SlideFacts facts; };
    void putOptions(ShowOptions o);
    void open(PresentationDocument *d);
    void collectFacts();
    void take(const QList<std::pair<QString, Known>> &done, quint64 turn);
    void followLive();
    void watch();
    void reconcile(PresentationDocument *d, bool announcement);
    QHash<QString, QString> groupKeys() const;
    void publishSelection();
    /// Another place, such as the editor, says which slide is being worked on.
    void takeSelection();
    void setRows(const RowSelection &r);
    QString lastSelected() const;
    QString here(const QString &path) const;
    void liveStep(int d);

    Store<ShowOptions> store;
    SlideList *list;
    LibraryModel *lib = nullptr;
    AutoAdvance *moving = nullptr;
    QPointer<PresentationDocument> doc;
    QList<QMetaObject::Connection> docLinks, liveLinks;
    QSet<QString> watched;
    QHash<QString, std::shared_ptr<const SlideInfo>> infos;
    QHash<QString, Known> known;
    std::optional<ThemeLook> style_, verses;
    QString live, announced, elsewhere, announcedFile, trouble, digits;
    RowSelection rows;
    Cues beforeFrame;
    Mark target;
    Sheet question;
    double tallest = 16.0 / 9;
    bool arranging = false, running = false;
    /// A click is being carried out: the slide is under the pointer, so the page stays where it is.
    bool isCalm = false;
    void show(int row) { if (row >= 0 && !isCalm) emit reveal(row, false); }
    quint64 turn = 0;
    std::shared_ptr<std::atomic_bool> stop;
    QThreadPool pool;
    QTimer themeSoon, versesSoon;
};

} // namespace amvon
