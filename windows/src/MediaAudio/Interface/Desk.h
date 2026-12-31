#pragma once
#include "Bin.h"
#include "MediaAudio/Browser/Browser.h"
#include "DJDesk.h"
#include "Inspector.h"
#include "MediaAudio/Engine/Recorder.h"

namespace amvon::mediaui {

/// Everything the views of this module share. In QML: `Media`.
class MediaDesk : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Media)
    QML_SINGLETON
    Q_PROPERTY(amvon::mediaui::Bin *bin READ binDesk CONSTANT)
    Q_PROPERTY(amvon::mediaui::Bin *tracks READ trackDesk CONSTANT)
    Q_PROPERTY(amvon::mediaui::DJDesk *dj READ djDesk CONSTANT)
    Q_PROPERTY(amvon::mediaui::Inspector *inspector READ inspectorDesk CONSTANT)
    Q_PROPERTY(amvon::Recorder *recorder READ recorder CONSTANT)
    /// Settings of the module and of the workspace that its views change.
    Q_PROPERTY(QObject *settings READ settingsMap CONSTANT)
    Q_PROPERTY(amvon::TransportLane *video READ videoLane CONSTANT)
    Q_PROPERTY(amvon::TransportLane *audio READ audioLane CONSTANT)
    Q_PROPERTY(amvon::TransportLane *announcements READ announcementLane CONSTANT)
    Q_PROPERTY(amvon::TransportLane *web READ webLane CONSTANT)
    Q_PROPERTY(amvon::Browser *browser READ browser CONSTANT)
    /// Its place among the video inputs.
    Q_PROPERTY(QString browserInput READ browserInput CONSTANT)
    /// The message at the top of the bins: {text, isError, button}, or nothing.
    Q_PROPERTY(QVariantMap notice READ notice NOTIFY noticeChanged)
    /// There is music to start.
    Q_PROPERTY(bool hasPlaylists READ hasPlaylists NOTIFY playlistsChanged)
    /// Tracks chosen to play after the current one.
    Q_PROPERTY(QStringList upNext READ upNext NOTIFY upNextChanged)
    /// [{value, title}] of the sound cards. An empty value: the one of the system.
    Q_PROPERTY(QVariantList outputs READ outputs NOTIFY outputsChanged)
    Q_PROPERTY(QString defaultOutput READ defaultOutput NOTIFY outputsChanged)
    /// Audience screens for the recording. An empty value: the first one.
    Q_PROPERTY(QVariantList screens READ screens NOTIFY screensChanged)
    Q_PROPERTY(QVariantList scalings READ scalings CONSTANT)
    Q_PROPERTY(QVariantList modes READ modes CONSTANT)
    Q_PROPERTY(QVariantList transitions READ transitions CONSTANT)
    /// Forms of the recorded picture, [{value, title}]: only what this computer can write.
    Q_PROPERTY(QVariantList codecs READ codecs NOTIFY codecsChanged)
    /// The recorded form that was chosen on a Mac and is not there on this computer, or nothing.
    Q_PROPERTY(QString codecNote READ codecNote NOTIFY codecsChanged)
    Q_PROPERTY(QString revealTitle READ reveal CONSTANT)
public:
    explicit MediaDesk(MediaEngine *e);
    ~MediaDesk() override;
    static MediaDesk *instance();
    static MediaDesk *create(QQmlEngine *, QJSEngine *);
    MediaEngine *const engine;
    Bin bin, tracks;
    DJDesk dj;
    Inspector inspector;

    Bin *binDesk() { return &bin; }
    Bin *trackDesk() { return &tracks; }
    DJDesk *djDesk() { return &dj; }
    Inspector *inspectorDesk() { return &inspector; }
    Recorder *recorder() { return engine->recorder.get(); }
    QObject *settingsMap() { return &settings; }
    TransportLane *videoLane() { return &engine->video; }
    TransportLane *audioLane() { return &engine->audio; }
    TransportLane *announcementLane() { return &engine->announcements; }
    TransportLane *webLane() { return &engine->web; }
    Browser *browser() { return engine->browser.get(); }
    static QString browserInput() { return text(MediaEngine::browserID); }
    QVariantMap notice() const;
    bool hasPlaylists() const { return !startMenu().isEmpty(); }
    QStringList upNext() const { QStringList r; for (const auto &i : engine->upNext()) r.append(text(i)); return r; }
    QVariantList outputs() const;
    QString defaultOutput() const { return engine->outputs.defaultName(); }
    QVariantList screens() const;
    static QVariantList scalings();
    static QVariantList modes();
    static QVariantList transitions();
    static QString reveal() { return revealTitle(); }
    QVariantList codecs() const;
    QString codecNote() const;
    /// Asks what this computer can encode. The answer comes with `codecsChanged`.
    Q_INVOKABLE void findCodecs();
    Q_INVOKABLE void chooseRecordFolder();
    /// Opens the inspector with the item clicked last, or with what it shows already.
    void editSelected();
    /// How long a recording fits on the disk with the settings of now: {text, isLow}.
    Q_INVOKABLE QVariantMap recordSpace() const;

    /// Does what the message offers, and closes it.
    Q_INVOKABLE void useNotice();
    Q_INVOKABLE void dismiss() { engine->dismiss(); }
    Q_INVOKABLE void locateAll() { engine->locateAll(); }
    Q_INVOKABLE void inspect(const QString &id) { engine->inspect(QUuid(id)); }
    Q_INVOKABLE bool isKept(const QString &id) const { return engine->library.item(QUuid(id)) != nullptr; }

    // MARK: Transport
    Q_INVOKABLE void toggle(const QString &layer) { engine->perform({PlaybackAction::Kind::Toggle, 0}, at(layer)); }
    Q_INVOKABLE void seek(const QString &layer, double to) { engine->perform({PlaybackAction::Kind::Seek, to}, at(layer)); }
    Q_INVOKABLE void skip(const QString &layer, double by) { engine->perform({PlaybackAction::Kind::Skip, by}, at(layer)); }
    Q_INVOKABLE void step(const QString &layer, int by) { engine->step(by, at(layer)); }
    Q_INVOKABLE void jumpToLast(const QString &layer) { engine->jumpToLast(30, at(layer)); }
    Q_INVOKABLE void jumpToNextMarker(const QString &layer) { engine->jumpToNextMarker(at(layer)); }
    Q_INVOKABLE void goBack(const QString &layer) { engine->goBack(at(layer)); }
    Q_INVOKABLE void clear(const QString &layer) { engine->context->commands()->run(Command::clear(at(layer))); }
    Q_INVOKABLE void record(bool on) { engine->context->commands()->run(Command::record(on)); }

    // MARK: Menus
    /// The rows of a menu, by name: place, places, newPlace, trackLists, item, inputs, djAdd, djPad, djTracks, start, presets, command
    Q_INVOKABLE QVariantList rows(const QString &name, const QString &what = {});
    /// The chosen row. When it needs an answer first, that is returned: {title, detail, action, value, wantsName, id}.
    Q_INVOKABLE QVariantMap run(int id);
    Q_INVOKABLE void answer(int id, const QString &name = {});
    MenuLines build(const QString &name, const QString &what = {});
    MenuLines itemMenu(Bin &b, const QUuid &id);
    MenuLines placeMenu(Bin &b, const QUuid &id);
    MenuLines placesMenu(Bin &b);
    static MenuLine newPlace(Bin &b);
    /// Every playlist with music: those of the DJ panel do what their button there does.
    MenuLines startMenu() const;

    /// The letter of a shortcut with Ctrl that is pressed in a list, whatever keyboard is active: "A", "C", "V". Empty for anything else.
    Q_INVOKABLE static QString letter(int key, int modifiers, int scan);

    // MARK: Times
    Q_INVOKABLE static QString left(double seconds) { return times::left(seconds); }
    Q_INVOKABLE static QString passed(double seconds) { return times::passed(seconds); }
    Q_INVOKABLE static QString exact(double seconds) { return times::exact(seconds); }
    /// Not a number: the words are no time.
    Q_INVOKABLE static double read(const QString &typed) { return times::read(typed).value_or(std::nan("")); }
signals:
    void noticeChanged();
    void playlistsChanged();
    void upNextChanged();
    void outputsChanged();
    void screensChanged();
    void codecsChanged();
    /// The bin should take the keyboard and show this item.
    void found(const QString &id);
private:
    static OutputLayer at(const QString &layer) { return json::named<OutputLayer>(layer).value_or(OutputLayer::Media); }
    QVariantList publish(const MenuLines &l);
    void fields();
    double recordRate() const;
    LiveMap settings;
    /// Not asked yet.
    std::optional<bool> hevc;
    QList<MenuLine> offered;
};

} // namespace amvon::mediaui
