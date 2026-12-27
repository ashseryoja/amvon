#pragma once
#include "MediaAudio/Library/MediaLibrary.h"
#include "Playback.h"

namespace amvon {

class MediaEngine;

/// Runs the playlists of the DJ panel: one press starts a track, and what happens afterwards follows from the rules of its playlist.
/// Everything it plays goes through `live.audio` like any other sound, so the transport, clearing and the outputs need not know about it.
class DJ : public QObject {
    Q_OBJECT
public:
    /// Music that was interrupted. It stays loaded, so it goes on from exactly where it stopped.
    struct Held { std::shared_ptr<MediaPlayback> playback; QUuid playlist; bool plays = true; };
    /// How the change of `live.audio` that follows should sound.
    struct Plan {
        QUuid stamp;
        double fadeOut = 0, fadeIn = 0;
        bool holds = false;
        std::shared_ptr<MediaPlayback> returning;
        bool plays = true;
        std::optional<double> place;
    };
    explicit DJ(MediaEngine *e) : engine(e) {}
    /// The playlist that plays now, and the music waiting for it to finish.
    const QUuid &current() const { return now; }
    const std::optional<Held> &held() const { return waits; }

    /// One key does it all: it starts the playlist, and pressed again it puts an end to it.
    bool press(const QUuid &id);
    /// Plays a track, chosen by the playlist unless one is given.
    bool start(const QUuid &id, const QUuid &track = {});
    /// The next track of the playlist that plays.
    void step(int d);
    /// Ends what plays and lets the music from before go on.
    void goBack(std::optional<double> fadeOut = {});
    /// Fades everything out, including music that waits.
    void stop(std::optional<double> fadeOut = {});

    // What the engine asks.
    /// The plan for a change this class makes. Any other change means that something else took over the sound.
    std::optional<Plan> plan(const std::optional<LiveMedia> &next);
    void prepare(MediaPlayback &p, const Plan &plan);
    /// A track is over, or for the crossfade is about to be. True when something else takes over.
    bool ended(MediaPlayback &p, bool early);
    /// A track that cannot be played must not leave a silence: another one takes its place.
    void changedPhase(MediaPlayback &p);
    /// Changed rules are heard at once.
    void listsChanged();
signals:
    void changed();
private:
    const MediaPlaylist *list(const QUuid &id) const;
    std::optional<DJRules> rules() const;
    bool isAlive() const;
    void begin(const MediaItem &track, const QUuid &playlist, Plan plan, bool keepsHeld);
    void change(const std::optional<LiveMedia> &m, const Plan &plan);
    void letGo();
    void remember();
    MediaEngine *engine;
    QUuid now;
    std::optional<Held> waits;
    std::optional<Plan> expected;
    QHash<QUuid, QUuid> last;
    QHash<QUuid, std::pair<QUuid, double>> places;
    QList<QUuid> history;
    QSet<QUuid> broken;
};

} // namespace amvon
