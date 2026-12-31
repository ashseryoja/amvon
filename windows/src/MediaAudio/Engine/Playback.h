#pragma once
#include "Source.h"

namespace amvon {

/// Plays one item: loading, in and out points, loops, fades and markers. All outputs share its feed. Lives on the main thread.
class MediaPlayback : public QObject {
    Q_OBJECT
public:
    enum class Phase { Loading, Playing, Paused, Ended, Failed };
    MediaPlayback(const LiveMedia &m, Mixer *mixer, bool autoplay = true);
    ~MediaPlayback() override { stop(); }

    const QUuid stamp;
    const std::shared_ptr<SurfaceFeed> feed;
    /// Belongs to the layer of the announcements.
    bool isAnnounced = false;
    const MediaItem &item() const { return item_; }
    Phase phase() const { return phase_; }
    /// Why it failed.
    const QString &problem() const { return problem_; }
    std::function<void()> onChange;
    /// The end was reached, or for `next` is near enough to start the following item. True means something else took over.
    std::function<bool(bool early)> onEnd;
    std::function<void(const MediaMarker &)> onMarker;
    /// Seconds before the end at which `next` may already start the following item.
    std::function<double()> lead;

    double master() const { return master_; }
    void setMaster(double v) { if (v == master_) return; master_ = v; applyGain(); }
    // Rules of a DJ playlist, which come before the item's own: volume, seconds to play at most, and what follows.
    double level() const { return level_; }
    void setLevel(double v) { if (v == level_) return; level_ = v; applyGain(); }
    void setLongest(std::optional<double> v) { if (v == longest) return; longest = v; offeredNext = false; applyPart(); }
    void setFollows(std::optional<PlaybackMode> v) { if (v == follows) return; follows = v; modeChanged(); }
    const QByteArray &device() const { return device_; }
    void setDevice(const QByteArray &d) { if (d == device_) return; device_ = d; if (source) source->setDevice(d); }

    bool isStill() const { return item_.kind == MediaItem::Kind::Image; }
    bool isPlaying() const { return phase_ == Phase::Playing || (phase_ == Phase::Loading && wantsPlay); }
    std::optional<double> duration() const { return duration_; }
    double inPoint() const;
    double outPoint() const;
    /// It stops while the music still goes on, so its end needs a fade.
    bool isCut() const { return duration_ && outPoint() < *duration_ - 0.05; }
    double position() const;
    std::optional<double> remaining() const { return duration_ ? std::optional(std::max(0.0, outPoint() - position())) : std::nullopt; }
    /// Grows with every fade, so that what was planned for the end of one can tell that another took its place.
    int fades() const { return fades_; }
    /// 1 is full; fades run evenly between 0 and 1.
    double fadeLevel() const { return source ? source->level() : fadeTo; }

    /// `now`: a still picture is there when this returns.
    void load(const std::optional<QString> &path, bool now = false);
    void play();
    void pause();
    void seek(double t);
    void stop();
    void update(const MediaItem &i);
    void fade(std::optional<double> from, double to, double seconds);
    /// Something moves that has to be looked at.
    bool isBusy() const { return !stopped && ((phase_ == Phase::Playing && (!isStill() || stillEnds)) || phase_ == Phase::Loading); }
    /// Called about 50 times a second while it plays.
    void tick(double now);
private:
    PlaybackMode mode() const { return follows ? *follows : item_.playback; }
    /// What comes at the end is different now: a loop that was getting ready is called off, or gets ready.
    void modeChanged() { offeredNext = false; if (isStill()) armStill(); else applyPart(); }
    void setPhase(Phase p) { if (p == phase_) return; phase_ = p; if (onChange) onChange(); }
    void fail(const QString &why) { if (stopped || phase_ == Phase::Failed) return; problem_ = why; setPhase(Phase::Failed); }
    void open(const QString &path, bool keeps);
    void applyGain() { if (source) source->setGain(item_.volume * master_ * level_); }
    void applyPart();
    void show(const QImage &i);
    void showAnimation(const stills::Animation &a);
    void armStill();
    void cross(double a, double b);
    MediaItem item_;
    Phase phase_ = Phase::Loading;
    QString problem_;
    Mixer *mixer;
    std::unique_ptr<Source> source;
    std::optional<double> duration_, longest, seekTarget, stillEnds, stillLeft;
    std::optional<PlaybackMode> follows;
    double master_ = 1, level_ = 1;
    QByteArray device_;
    bool wantsPlay, stopped = false, offeredNext = false, isReady = false;
    double lastPosition = 0, fadeFrom = 1, fadeTo = 1, fadeSeconds = 0;
    int turns = 0, fades_ = 0;
    Source::Part part;
    // Moving pictures.
    stills::Animation frames;
    int frame = 0;
    QTimer frameTimer;
};

} // namespace amvon
