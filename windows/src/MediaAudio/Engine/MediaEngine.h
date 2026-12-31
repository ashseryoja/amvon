#pragma once
#include "DJ.h"
#include "Lanes.h"
#include "Recorder.h"
#include "VideoInputs.h"
#include <QMediaDevices>

namespace amvon {

class Browser;

/// Sound cards that can play. The list follows plugging and unplugging.
class SoundOutputs : public QObject {
    Q_OBJECT
public:
    struct Device { QString id, name; bool operator==(const Device &) const = default; };
    SoundOutputs();
    const QList<Device> &all() const { return list; }
    bool has(const QString &id) const { for (const auto &d : list) if (d.id == id) return true; return false; }
    /// The one the system uses.
    const QString &defaultName() const { return standard; }
signals:
    void changed();
private:
    void reload();
    QMediaDevices watch;
    QList<Device> list;
    QString standard;
};

/// What a layer showed before the item that is on it now. A video that clears itself at its end gives the layer back to it.
struct Before {
    LiveMedia media;
    /// Stays loaded while such a video runs, so it goes on from exactly where it stopped.
    std::shared_ptr<MediaPlayback> playback;
    double position = 0;
    bool plays = true;
};

/// Owns everything that plays. Follows `LiveState`, so slides, macros, the network and the bins all work the same way.
class MediaEngine : public QObject, public MediaSurfaceProvider, public PlaybackController {
    Q_OBJECT
public:
    MediaEngine(AppContext *c, bool silent, const QString &cacheFolder = {});
    ~MediaEngine() override;
    AppContext *const context;
    SettingsBox settings;
    MediaCatalog catalog;
    MediaLibrary library;
    Mixer mixer;
    SoundOutputs outputs;
    CaptureDevices devices;
    const std::unique_ptr<Recorder> recorder;
    /// Playlists that start with one key and give way to each other.
    DJ dj;
    TransportLane video{OutputLayer::Media}, audio{OutputLayer::Audio}, announcements{OutputLayer::Announcements};
    /// A web page, for the operator and as a video input.
    const std::unique_ptr<Browser> browser;
    /// The web page on air.
    TransportLane web{OutputLayer::VideoInput};
    /// Its place among the inputs.
    static inline const QUuid browserID{0x7B0C5A52, 0x0C5E, 0x4B0B, 0x9C, 0x38, 0x4B, 0x1E, 0x6A, 0x3D, 0x9E, 0x11};
    static MediaItem browserItem();

    bool isSilent() const { return mixer.isSilent(); }
    void post(const QString &text, bool error = true, const QString &button = {}, std::function<void()> action = {});
    const std::optional<Notices::Notice> &notice() const { return context->ui()->notices()->now(); }
    void dismiss() { context->ui()->notices()->dismiss(); }
    // MARK: After this track
    /// Tracks chosen to play right after the current one, whatever its own end or the rules of its playlist say.
    const QList<QUuid> &upNext() const { return queue; }
    /// Something can be waited for: a track that plays or was paused.
    bool hasTrack() const { return sound_ && sound_->phase() != MediaPlayback::Phase::Failed && sound_->phase() != MediaPlayback::Phase::Ended; }
    /// Puts tracks behind the one that plays, in the order of their playlist, or takes them back out.
    void playAfter(const QSet<QUuid> &ids);
    void unqueue(const QSet<QUuid> &ids);
    /// Item shown in the inspector.
    const QUuid &inspected() const { return looked; }
    void inspect(const QUuid &id);

    const std::shared_ptr<MediaPlayback> &picture() const { return picture_; }
    const std::shared_ptr<MediaPlayback> &sound() const { return sound_; }
    /// The picture or video of the announcements. It runs beside the main one.
    const std::shared_ptr<MediaPlayback> &announced() const { return announced_; }

    /// Takes over what is on air. The signals of `LiveState` come in no certain order, so whoever needs the players first asks for them here.
    void follow();
    /// Plays from the bin. Clicking what already plays starts it again.
    void play(const MediaItem &i);
    bool goBack(OutputLayer layer);
    /// Releases music that was waiting and will not come back.
    void drop(const std::shared_ptr<MediaPlayback> &p);
    double pictureFade() const;

    QQuickItem *makeItem(const LiveMedia &media, QQuickItem *parent) override;
    QQuickItem *makeInputItem(const QUuid &input, QQuickItem *parent) override;
    bool isInFront(const QUuid &input) const override { return input == browserID; }

    /// Starts an input, or joins it when it already runs. Balance with `release`.
    std::shared_ptr<InputSession> hold(const QUuid &input);
    void release(const QUuid &input, double after = 0);
    std::shared_ptr<InputSession> session(const QUuid &id) const { return sessions.value(id); }

    /// A silent copy for the inspector. Release it with `endPreview`.
    std::shared_ptr<MediaPlayback> preview(const MediaItem &i);
    void endPreview(const std::shared_ptr<MediaPlayback> &p);

    std::optional<PlaybackStatus> playback(OutputLayer layer) const override;
    bool perform(const PlaybackAction &action, OutputLayer layer) override;
    void jumpToLast(double seconds, OutputLayer layer);
    void jumpToNextMarker(OutputLayer layer);
    void step(int d, OutputLayer layer);
    TransportLane *lane(OutputLayer l) { return l == OutputLayer::Media ? &video : l == OutputLayer::Audio ? &audio : l == OutputLayer::Announcements ? &announcements : l == OutputLayer::VideoInput ? &web : nullptr; }
    void publish();

    void locate(const QUuid &id);
    void locateAll();
    void add(const QStringList &paths, const QUuid &playlist, const QUuid &before = {});
    /// Takes items out of the bins and says so. The files stay, and the message or Ctrl+Z brings the items back.
    void remove(const QSet<QUuid> &ids);
    void removePlaylist(const QUuid &id);
    /// The program ends: nothing plays on, nothing is lost.
    void finish();
signals:
    void queueChanged();
    void inspectedChanged();
    /// An input was started, stopped or changed its state.
    void sessionsChanged();
private:
    using Player = std::shared_ptr<MediaPlayback>;
    bool handle(const Command &c);
    void shown(const QString &cue);
    void shownOn(const std::optional<LiveSlide> &slide, OutputLayer layer, const ProCue &cue);
    void pictureChanged(const std::optional<LiveMedia> &m, OutputLayer layer);
    void soundChanged(const std::optional<LiveMedia> &m);
    void inputChanged(const std::optional<QUuid> &id);
    void replace(const Player &old, const std::optional<LiveMedia> &by, OutputLayer layer, double d);
    void forget(OutputLayer layer);
    Player make(const LiveMedia &m, double volume);
    void begin(const Player &p, double fadeIn);
    void retire(const Player &p, double d, double visible);
    void changed(MediaPlayback *p);
    bool ended(MediaPlayback *p, bool early);
    void setQueue(const QList<QUuid> &q);
    bool playQueued();
    /// A track that something waits for ends once, even one that would go round and round.
    void followQueue();
    void binChanged();
    void applySettings();
    void applyDevice();
    void devicesChanged();
    void tick();
    void wake();
    QByteArray outputDevice() const;
    Player &place(OutputLayer l) { return l == OutputLayer::Announcements ? announced_ : picture_; }
    const Player &playing(OutputLayer l) const;
    std::optional<LiveMedia> onAir(OutputLayer l) const { return l == OutputLayer::Announcements ? context->live()->announcementMedia() : context->live()->media(); }
    void putOnAir(const std::optional<LiveMedia> &m, OutputLayer l) { if (l == OutputLayer::Announcements) context->live()->setAnnouncementMedia(m); else context->live()->setMedia(m); follow(); }
    QList<Player> waiting() const;
    QList<Player> audible() const;

    Player picture_, sound_, announced_;
    QList<Player> leaving, previews;
    /// What was on the main picture and on the announcements before.
    QHash<OutputLayer, Before> before;
    std::optional<LiveMedia> seenPicture, seenAnnounced, seenSound;
    std::optional<QUuid> seenInput;
    /// An item that ended is starting the one after it.
    bool movesOn = false, restart = false, isOver = false;
    QHash<QUuid, std::shared_ptr<InputSession>> sessions;
    QHash<QUuid, int> users;
    std::optional<QUuid> liveInput;
    QTimer clock, wants;
    std::shared_ptr<void> exact;
    double lastPublish = 0;
    QList<QUuid> queue;
    QUuid looked;
};

/// It takes itself off the screen when it is over, so it only passes through.
bool leavesAtEnd(const MediaItem &i);

} // namespace amvon
