#pragma once
#include "Live.h"
#include "Notices.h"
#include "Undo.h"
#include <QJSValue>
#include <QUrl>
#include <memory>

class QQuickItem;
class QQuickWindow;
class QQmlEngine;
class QJSEngine;

namespace amvon {

/// Supplies pictures for the media and video-input layers. Implemented by MediaAudio; every output, preview and signal asks for an item of its own.
class MediaSurfaceProvider {
public:
    virtual ~MediaSurfaceProvider() = default;
    /// An item that fills `parent` and shows the media with its size, effects and end. The caller deletes it. Nothing for media without a picture.
    virtual QQuickItem *makeItem(const LiveMedia &media, QQuickItem *parent) = 0;
    virtual QQuickItem *makeInputItem(const QUuid &input, QQuickItem *parent) = 0;
    /// Cameras lie under the media, as in ProPresenter. An input that says so here lies over it, under the words.
    virtual bool isInFront(const QUuid &) const { return false; }
};
/// Everything Amvon plays, handed on while it plays. Implemented by MediaAudio for outputs that carry sound.
class SoundSource {
public:
    virtual ~SoundSource() = default;
    /// `receive` gets interleaved stereo at 48 kHz on a thread of the source, for as long as somebody keeps the returned object.
    virtual std::shared_ptr<void> listen(std::function<void(const float *samples, int frames)> receive) = 0;
};
/// Where a playing file is, in seconds from its start.
struct PlaybackStatus {
    double position = 0;
    std::optional<double> duration;
    bool isPlaying = false;
    bool operator==(const PlaybackStatus &) const = default;
};
struct PlaybackAction {
    enum class Kind { Play, Pause, Toggle, Seek, Skip };
    Kind kind = Kind::Toggle;
    double seconds = 0;
};
/// Transport for whatever is on the `media` and `audio` layers. Implemented by MediaAudio, used by remote control and timelines.
class PlaybackController {
public:
    virtual ~PlaybackController() = default;
    /// Nothing when the layer is empty or has nothing that plays, such as a still picture.
    virtual std::optional<PlaybackStatus> playback(OutputLayer layer) const = 0;
    virtual bool perform(const PlaybackAction &action, OutputLayer layer) = 0;
};

/// Where modules place their interface. The app shell only lays these out.
/// Slots: mode, sidebar, bottom, preview, transport, tool, settings, window, toolbar, center.
class UIRegistry : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    /// Selected main mode: "show", "edit", "bible" or "browser", which takes the place of the slides and leaves the panels around them.
    Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY modeChanged)
    Q_PROPERTY(QString tool READ tool WRITE setTool NOTIFY toolChanged)
    /// The open page of the settings, an entry of the slot `settings`. Empty: the first one.
    Q_PROPERTY(QString settingsPage READ settingsPage WRITE setSettingsPage NOTIFY settingsPageChanged)
    Q_PROPERTY(QVariantList menus READ menus NOTIFY menusChanged)
    /// Messages for the operator.
    Q_PROPERTY(amvon::Notices *notices READ notices CONSTANT)
    /// The icon beside the clock, with a small window for the slot `tray`. `hasTray`: this system has a place for it. Kept by the app.
    Q_PROPERTY(bool showsTray READ showsTray WRITE setShowsTray NOTIFY showsTrayChanged)
    Q_PROPERTY(bool hasTray READ hasTray NOTIFY showsTrayChanged)
public:
    struct Entry { QString id, slot, title, symbol; int order = 100; QUrl view; };
    struct MenuItem { QString id, menu, title; KeyShortcut key; std::function<void()> action; std::function<bool()> isEnabled; std::function<QString()> titleNow = {}; };
    struct Item { QString title; KeyShortcut key; std::function<void()> action; std::function<bool()> isEnabled = {}; };
    using QObject::QObject;
    Notices *notices() { return &messages; }

    /// `view`: a QML file of the module, for example "qrc:/qt/qml/Amvon/ShowUI/ShowMode.qml".
    void add(const char *slot, const QString &id, const QString &title, const QString &symbol, const QUrl &view, int order = 100);
    /// Adds a command to a menu: "File", "Edit", "View", "Presentation", "Media", "DJ", "Screens", "Window", "Help". A title of "-" makes a line. Its shortcut works in the whole app.
    void addMenu(const QString &menu, const QString &title, const KeyShortcut &key, std::function<void()> action, std::function<bool()> isEnabled = {});
    /// The same for an item whose name follows what goes on: `titleNow` is asked when the menu opens, `title` stays its name everywhere else.
    void addMenu(const QString &menu, const QString &title, const KeyShortcut &key, std::function<void()> action, std::function<bool()> isEnabled, std::function<QString()> titleNow);
    /// Replaces the items `owner` added to a menu before, for menus built from the user's own lists.
    void setMenu(const QString &menu, const QString &owner, const QList<Item> &items);
    const QList<MenuItem> &menuItems() const { return items; }
    /// What a shortcut does already, apart from the menu items `owner` keeps up to date with `setMenu`. Empty: it is free.
    QString use(const KeyShortcut &s, const QString &owner = {}) const;
    /// Runs the menu item with this shortcut. `typing`: a text field has the focus.
    bool trigger(const KeyShortcut &s, bool typing);

    const QString &mode() const { return m; }
    void setMode(const QString &v) { if (v == m) return; m = v; emit modeChanged(); }
    const QString &tool() const { return t; }
    void setTool(const QString &v) { if (v == t) return; t = v; emit toolChanged(); }
    /// Goes back to the tool that was open last, and remembers every other one that is chosen.
    void keepTool();
    const QString &settingsPage() const { return pageOfSettings; }
    void setSettingsPage(const QString &v) { if (v == pageOfSettings) return; pageOfSettings = v; emit settingsPageChanged(); }
    /// Opens the settings at one of their pages.
    Q_INVOKABLE void openSettings(const QString &page) { setSettingsPage(page); openWindow(QStringLiteral("settings")); }
    bool showsTray() const { return tray; }
    void setShowsTray(bool v) { if (v == tray) return; tray = v; emit showsTrayChanged(); }
    bool hasTray() const { return trays; }
    void setHasTray(bool v) { if (v == trays) return; trays = v; emit showsTrayChanged(); }
    /// [{id, slot, title, symbol, order, view}] in their order.
    Q_INVOKABLE QVariantList entries(const QString &slot) const;
    /// [{menu, items: [{id, title, key, enabled}]}]
    QVariantList menus() const;
    Q_INVOKABLE void activate(const QString &menuItem);
    /// Opens a `window` entry, "settings" or "main" by id.
    Q_INVOKABLE void openWindow(const QString &id) { emit windowRequested(id); }
    /// Opens a window of ours around `view`, for what can be open several times, such as the slide of a prop. It is deleted when it closes. Set by the app.
    std::function<QQuickWindow *(const QString &title, const QUrl &view, const QVariantMap &properties)> newWindow;
    /// Asked before the menus while a shortcut is looked up: what has the keyboard, for example the canvas of the editor, may take it. True when it did.
    std::function<bool(const KeyShortcut &s, bool typing)> keysFirst;
    /// What Ctrl+F does in a mode that has something of its own to search, by its id. Elsewhere it looks for songs.
    QHash<QString, std::function<void()>> finders;
signals:
    void entriesChanged();
    void menusChanged();
    void modeChanged();
    void toolChanged();
    void settingsPageChanged();
    void showsTrayChanged();
    void windowRequested(const QString &id);
private:
    Notices messages;
    QList<Entry> all;
    QList<MenuItem> items;
    QString m = QStringLiteral("show"), t;
    QString pageOfSettings;
    bool tray = true, trays = false;
};

/// Shared services handed to every module. In QML: `App`, from `import Amvon.Core`.
class AppContext : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(App)
    QML_SINGLETON
    Q_PROPERTY(amvon::Workspace *workspace READ workspace CONSTANT)
    Q_PROPERTY(amvon::DocumentStore *documents READ documents CONSTANT)
    Q_PROPERTY(amvon::LiveState *live READ live CONSTANT)
    Q_PROPERTY(amvon::CommandCenter *commands READ commands CONSTANT)
    Q_PROPERTY(amvon::UIRegistry *ui READ ui CONSTANT)
    Q_PROPERTY(amvon::UndoHub *undo READ undo CONSTANT)
public:
    explicit AppContext(Workspace *workspace, QObject *parent = nullptr);
    ~AppContext() override;
    /// The one of this program: QML asks for it here.
    static AppContext *instance();
    static AppContext *create(QQmlEngine *, QJSEngine *);

    Workspace *workspace() const { return ws; }
    DocumentStore *documents() const { return docs; }
    LiveState *live() const { return state; }
    CommandCenter *commands() const { return center; }
    UIRegistry *ui() const { return registry; }
    /// Undo of the main window. Playlists, media and other lists take part through it.
    UndoHub *undo() const { return hub; }
    /// Writes every presentation and every list. Answers with the presentations that could not be saved.
    QList<PresentationDocument *> saveAll();
    /// Says what was just taken out of a list or changed there. Its button does what Ctrl+Z does, so the message goes as soon as something else is changed.
    /// `by`: the undo of a window of its own.
    void postUndoable(const QString &text, UndoHub *by = nullptr);
    /// The place to link a file from that was just added; see `Workspace::home`. Says so when it cannot be used.
    std::optional<QString> take(const QString &file, bool passing = false);
    /// Asks for files of these kinds in the dialog of the system: `App.choose({ title: "Choose a picture", kinds: ["image"], many: false }, urls => …)`.
    Q_INVOKABLE void choose(const QVariantMap &wish, const QJSValue &then) const;
    MediaSurfaceProvider *mediaSurfaces = nullptr;
    PlaybackController *playback = nullptr;
    SoundSource *sound = nullptr;
    /// Opens the full slide editor on a slide kept outside presentations, such as a prop or a mask. `save` runs after every change. Set by EditorUI.
    std::function<void(const QString &title, const ProSlide &slide, std::function<void(const ProSlide &)> save)> editSlide;
    /// Opens the small window in which the words of one slide are fixed, over the place where that slide lies in `window`. It keeps to `room`, the slides, so that nothing beside them is covered. Set by EditorUI.
    std::function<void(const QString &cue, PresentationDocument *document, const QRectF &place, const QRectF &room, QQuickWindow *window)> quickEdit;

    LookSpec look() const;
    /// Finds the file behind a media reference: its stored path first, then the same place in this user's folders, then the workspace media folder by name.
    /// The folder of this user that a path in a file is relative to, by the number the format gives it (`ProMedia::relativeRoot`).
    static QString folder(int relativeRoot);
    std::optional<QString> resolve(const ProMedia &m) const;
    std::optional<QString> resolve(const QUrl &u) const;
    /// Where the media in these objects really is, by its address in the file. Looked up before drawing, because that happens on other threads. What is gone is left out.
    QHash<QUrl, QString> files(const QList<ProElement> &elements) const;
    std::optional<MediaItem> mediaItem(const ProMedia &m) const;
signals:
    void didShow(amvon::PresentationDocument *document, const QString &cue);
    /// Sent when next/previous runs past a presentation; the value is the direction. Playlists use it to continue.
    void reachedEnd(int direction);
    /// Sent right before everything is saved: what is still being typed goes to its place now.
    void willSave();
private:
    Workspace *ws;
    DocumentStore *docs;
    LiveState *state;
    CommandCenter *center;
    UIRegistry *registry;
    UndoHub *hub;
};

/// One area of responsibility. `activate` registers command handlers, views and menu items.
class FeatureModule {
public:
    virtual ~FeatureModule() = default;
    virtual void activate(AppContext *context) = 0;
    /// The program is about to end: stop what plays, write what waits.
    virtual void finish() {}
};

} // namespace amvon
