#pragma once
#include "Render/Fields.h"
#include "Commands.h"
#include "Core/EditedList.h"
#include "Core/RowList.h"
#include "Engine.h"
#include <QColor>
#include <QQmlEngine>

namespace amvon {

/// A list with this and that inside: timers, props or macros.
enum class ToolSection { Timers, Props, Macros };

/// Everything the views of this module share. In QML: `Tools`.
class LiveTools : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Tools)
    QML_SINGLETON
    /// The page of the Live tools window: "timers", "props", "macros".
    Q_PROPERTY(QString section READ sectionName WRITE setSectionName NOTIFY selectionChanged)
    /// The entry that is open there. Falls back to the first one.
    Q_PROPERTY(QString selected READ selected WRITE select NOTIFY selectionChanged)
    /// The timers panel shows how timers look on the screen instead of the list.
    Q_PROPERTY(bool isEditingLook MEMBER editingLook NOTIFY isEditingLookChanged)
    Q_PROPERTY(amvon::RowList *timers READ timerRows CONSTANT)
    Q_PROPERTY(amvon::RowList *props READ propRows CONSTANT)
    Q_PROPERTY(amvon::RowList *macros READ macroRows CONSTANT)
    /// What the Live tools window lists: rows, with a heading for every collection when there is more than one.
    Q_PROPERTY(amvon::RowList *entries READ entryRows CONSTANT)
    Q_PROPERTY(amvon::Problems *problems READ problemList CONSTANT)
    Q_PROPERTY(int timerCount READ timerCount NOTIFY countsChanged)
    Q_PROPERTY(int propCount READ propCount NOTIFY countsChanged)
    Q_PROPERTY(int macroCount READ macroCount NOTIFY countsChanged)
    Q_PROPERTY(bool anyRunning READ anyRunning NOTIFY runsChanged)
    Q_PROPERTY(bool allRunning READ allRunning NOTIFY runsChanged)
    Q_PROPERTY(bool anyMoved READ anyMoved NOTIFY runsChanged)
    Q_PROPERTY(bool propsShown READ propsShown NOTIFY propsShownChanged)
    Q_PROPERTY(QStringList propCollections READ propCollections NOTIFY collectionsChanged)
    Q_PROPERTY(QStringList macroCollections READ macroCollections NOTIFY collectionsChanged)
    /// Empty: all of them.
    Q_PROPERTY(QString propCollection MEMBER propFilter WRITE setPropFilter NOTIFY collectionsChanged)
    Q_PROPERTY(QString macroCollection MEMBER macroFilter WRITE setMacroFilter NOTIFY collectionsChanged)
    Q_PROPERTY(QString macroSearch MEMBER macroSearched WRITE setMacroSearch NOTIFY collectionsChanged)
    Q_PROPERTY(bool onePropAtATime READ onePropAtATime WRITE setOnePropAtATime NOTIFY settingsChanged)
    Q_PROPERTY(bool macrosAsList READ macrosAsList WRITE setMacrosAsList NOTIFY settingsChanged)
    Q_PROPERTY(bool hasSlideEditor READ hasSlideEditor NOTIFY selectionChanged)
    Q_PROPERTY(QStringList symbols READ symbols CONSTANT)
    // New ones begin with these.
    Q_PROPERTY(double timerSeconds READ timerSeconds WRITE setTimerSeconds NOTIFY settingsChanged)
    Q_PROPERTY(bool timerOverrun READ timerOverrun WRITE setTimerOverrun NOTIFY settingsChanged)
    Q_PROPERTY(QVariantMap propTransition READ propTransition WRITE setPropTransition NOTIFY settingsChanged)
    Q_PROPERTY(double propAutoClear READ propAutoClear WRITE setPropAutoClear NOTIFY settingsChanged)
public:
    explicit LiveTools(AppContext *context, std::unique_ptr<LiveClock> clock = std::make_unique<LiveClock>(), bool runsByItself = true, QObject *parent = nullptr);
    ~LiveTools() override;
    static LiveTools *instance();
    static LiveTools *create(QQmlEngine *, QJSEngine *);

    AppContext *const context;
    const std::unique_ptr<LiveClock> clock;
    LiveToolsSettings *const settings;
    Problems *const problemsSeen;
    LiveEngine *const engine;
    MacroRunner *const runner;

    // MARK: The lists, where everything can be taken back
    EditedList<TimerSpec> timers() const { return {ws()->timers, QStringLiteral("timer"), undo()}; }
    EditedList<PropSpec> props() const { return {ws()->props, QStringLiteral("prop"), undo()}; }
    EditedList<MacroSpec> macros() const { return {ws()->macros, QStringLiteral("macro"), undo()}; }
    UndoHub &undo() const { return *context->undo(); }

    // MARK: What the panels do
    Q_INVOKABLE void startAll() { engine->allTimers(Command::TimerCommand::Start); }
    Q_INVOKABLE void stopAll() { engine->allTimers(Command::TimerCommand::Stop); }
    Q_INVOKABLE void resetAll() { engine->allTimers(Command::TimerCommand::Reset); }
    /// Starts it, or stops it while it runs.
    Q_INVOKABLE void toggleTimer(const QString &id);
    Q_INVOKABLE void resetTimer(const QString &id) { engine->timer(QUuid(id), Command::TimerCommand::Reset); }
    Q_INVOKABLE void adjustTimer(const QString &id, double by) { engine->adjust(QUuid(id), by); }
    Q_INVOKABLE void showTimer(const QString &id, bool on) { context->commands()->run(Command::showTimer(QUuid(id), on)); }
    Q_INVOKABLE void showProp(const QString &id, bool on) { context->commands()->run(Command::prop(QUuid(id), on)); }
    Q_INVOKABLE void hideProps() { context->commands()->run(Command::clear(OutputLayer::Props)); }
    Q_INVOKABLE void runMacro(const QString &id);
    /// Moves an entry in front of another, or to the end.
    Q_INVOKABLE void move(const QString &section, const QString &id, const QString &before);
    /// Moves an entry of the open page by one place within its collection.
    Q_INVOKABLE void shift(const QString &id, int by);
    Q_INVOKABLE void duplicate(const QString &section, const QString &id);
    Q_INVOKABLE void remove(const QString &section, const QString &id);
    Q_INVOKABLE QString name(const QString &section, const QString &id) const;
    /// What people should know before they delete it; empty when nothing else needs it.
    Q_INVOKABLE QString warning(const QString &section, const QString &id) const;
    /// Opens the Live tools window at this entry; without one just at the page.
    Q_INVOKABLE void edit(const QString &section, const QString &id = {});
    Q_INVOKABLE void editLook();
    Q_INVOKABLE void openPropInEditor(const QString &id);
    Q_INVOKABLE void openLookInEditor();

    // MARK: New ones
    TimerSpec newTimer() const;
    QUuid addTimer(const std::optional<TimerSpec> &given = {});
    QUuid addProp(const QString &name, const ProSlide &slide);
    /// `id` and `name` are given when a song already refers to a macro nobody has.
    QString addMacro(const QString &id = {}, const QString &name = {}, const QString &collection = {});
    /// Adds one to the open page of the window and opens it there.
    Q_INVOKABLE void addHere();
    Q_INVOKABLE void newMacro(const QString &collection = {}) { edit(QStringLiteral("macros"), addMacro({}, {}, collection)); }
    Q_INVOKABLE void createMissing(const QString &id, const QString &name) { edit(QStringLiteral("macros"), addMacro(id, name)); }
    Q_INVOKABLE void newText();
    /// 0 rectangle, 1 ellipse, 2 rounded.
    Q_INVOKABLE void newShape(int shape);
    Q_INVOKABLE void newPicture(const QUrl &file);
    /// Slides of the open presentation: [{cue, title, slide, isLive}], and what is chosen in it.
    Q_INVOKABLE QVariantList openSlides() const;
    Q_INVOKABLE QString openName() const;
    Q_INVOKABLE QString chosenSlide() const;
    Q_INVOKABLE void newFromSlide(const QString &cue, bool withBackground);

    // MARK: Collections
    Q_INVOKABLE void renameCollection(const QString &from, const QString &to);
    Q_INVOKABLE void raiseCollection(const QString &name);
    /// Where the entries of a collection go when it is removed: to the one above it, or below the first. Empty when it is the only one.
    Q_INVOKABLE QString neighbour(const QString &collection) const;
    Q_INVOKABLE void removeCollection(const QString &name);
    /// Puts an entry of the open page into a collection, in front of another or to its end.
    Q_INVOKABLE void place(const QString &id, const QString &collection, const QString &before);
    static QStringList collections(const QStringList &used, const QStringList &order);

    // MARK: Small things for the views
    Q_INVOKABLE static bool hasSymbol(const QString &name);
    /// This symbol, or a bolt when there is no drawing for it.
    Q_INVOKABLE static QString symbol(const QString &name) { return hasSymbol(name) ? name : QStringLiteral("bolt"); }
    static QStringList symbols();
    Q_INVOKABLE static QString lengthText(double s) { return lengths::text(s); }
    /// Seconds, or nothing when it cannot be read.
    Q_INVOKABLE static QVariant parseLength(const QString &s) { const auto v = lengths::parse(s); return v ? QVariant(*v) : QVariant(); }
    Q_INVOKABLE static QString timeText(double s) { return timeOfDay::text(s); }
    Q_INVOKABLE static QVariant parseTime(const QString &s) { const auto v = timeOfDay::parse(s); return v ? QVariant(*v) : QVariant(); }
    Q_INVOKABLE QString shortcutUser(const QVariant &shortcut, const QString &macro) const;

    const ProSlide &slideOf(const PropSpec &p) const;
    QString sectionName() const { return named(page); }
    void setSectionName(const QString &s);
    QString selected() const;
    void select(const QString &id);
    static QString named(ToolSection s) { return s == ToolSection::Timers ? QStringLiteral("timers") : s == ToolSection::Props ? QStringLiteral("props") : QStringLiteral("macros"); }
    static ToolSection sectionOf(const QString &s) { return s == u"props" ? ToolSection::Props : s == u"macros" ? ToolSection::Macros : ToolSection::Timers; }

    RowList *timerRows() { return &timerList; }
    RowList *propRows() { return &propList; }
    RowList *macroRows() { return &macroList; }
    RowList *entryRows() { return &entryList; }
    Problems *problemList() const { return problemsSeen; }
    int timerCount() const { return int(ws()->timers.items().size()); }
    int propCount() const { return int(ws()->props.items().size()); }
    int macroCount() const { return int(ws()->macros.items().size()); }
    bool anyRunning() const;
    bool allRunning() const;
    bool anyMoved() const { return !engine->runs().isEmpty(); }
    bool propsShown() const { return !context->live()->props().isEmpty(); }
    QStringList propCollections() const;
    QStringList macroCollections() const;
    void setPropFilter(const QString &c) { if (c == propFilter) return; propFilter = c; fillProps(); emit collectionsChanged(); }
    void setMacroFilter(const QString &c) { if (c == macroFilter) return; macroFilter = c; fillMacros(); emit collectionsChanged(); }
    void setMacroSearch(const QString &c) { if (c == macroSearched) return; macroSearched = c; fillMacros(); emit collectionsChanged(); }
    bool onePropAtATime() const { return settings->config().onePropAtATime; }
    void setOnePropAtATime(bool v) { settings->edit([v](auto &c) { c.onePropAtATime = v; }); }
    bool macrosAsList() const { return settings->config().macrosAsList; }
    void setMacrosAsList(bool v) { settings->edit([v](auto &c) { c.macrosAsList = v; }); }
    bool hasSlideEditor() const { return bool(context->editSlide); }
    double timerSeconds() const { return settings->config().defaults.timerSeconds; }
    void setTimerSeconds(double v) { settings->edit([v](auto &c) { c.defaults.timerSeconds = v; }); }
    bool timerOverrun() const { return settings->config().defaults.timerOverrun; }
    void setTimerOverrun(bool v) { settings->edit([v](auto &c) { c.defaults.timerOverrun = v; }); }
    QVariantMap propTransition() const { return transitions::map(settings->config().defaults.propTransition); }
    void setPropTransition(const QVariantMap &m) { settings->edit([&m](auto &c) { c.defaults.propTransition = transitions::read(m); }); }
    /// 0: they stay.
    double propAutoClear() const { return settings->config().defaults.propAutoClear.value_or(0); }
    void setPropAutoClear(double v) { settings->edit([v](auto &c) { c.defaults.propAutoClear = v > 0 ? std::optional(v) : std::nullopt; }); }
signals:
    void selectionChanged();
    void isEditingLookChanged();
    void countsChanged();
    void runsChanged();
    void propsShownChanged();
    void collectionsChanged();
    void settingsChanged();
    /// Lights up a macro for a moment.
    void macroStarted(const QString &id);
private:
    bool handle(const Command &c);
    bool clearGroup(const QUuid &id);
    void fillTimers();
    void fillProps();
    void fillMacros();
    void fillEntries();
    Workspace *ws() const { return context->workspace(); }
    /// The same for whichever of the three lists it is.
    template<class F> auto with(ToolSection s, F f) const
    {
        if (s == ToolSection::Timers) return f(timers());
        if (s == ToolSection::Props) return f(props());
        return f(macros());
    }
    /// Collections of the open page, and where their order is kept. Timers have none.
    QStringList collections() const { return page == ToolSection::Props ? propCollections() : page == ToolSection::Macros ? macroCollections() : QStringList(); }
    void setCollections(const QString &name, const QStringList &order);

    ToolSection page = ToolSection::Timers;
    QHash<int, QString> open;
    bool editingLook = false;
    QString propFilter, macroFilter, macroSearched;
    RowList timerList, propList, macroList, entryList;
    struct Parsed { QByteArray data; ProSlide slide; };
    mutable QHash<QUuid, Parsed> parsed;
};

/// Runs macros from the keyboard and lists them in the Actions menu.
class ShortcutCenter : public QObject {
public:
    explicit ShortcutCenter(LiveTools *t);
    static QString owner(const LiveTools &t, const KeyShortcut &s, const QString &exceptMacro);
private:
    void build();
    LiveTools *tools;
};

} // namespace amvon
