#include "Playback.h"
#include <QThreadPool>

namespace amvon {

MediaPlayback::MediaPlayback(const LiveMedia &m, Mixer *mixer, bool autoplay) : stamp(m.stamp), feed(SurfaceFeed::make(m.item)), item_(m.item), mixer(mixer), wantsPlay(autoplay)
{
    frameTimer.setSingleShot(true);
    connect(&frameTimer, &QTimer::timeout, this, [this] {
        if (frames.frames.isEmpty() || phase_ != Phase::Playing) return;
        frame = int((frame + 1) % frames.frames.size());
        feed->setStill(frames.frames[frame]);
        frameTimer.start(frames.delays[frame]);
    });
}
double MediaPlayback::inPoint() const { return std::min(std::max(0.0, item_.inPoint), duration_ ? std::max(0.0, *duration_ - 0.1) : 1e18); }
double MediaPlayback::outPoint() const
{
    const double d = duration_.value_or(1e18), o = item_.outPoint.value_or(d), end = o > inPoint() + 0.05 ? std::min(o, d) : d;
    return longest ? std::min(end, inPoint() + std::max(0.1, *longest)) : end;
}
double MediaPlayback::position() const
{
    // While it loads it still stands at the start of the file, so the place it will start from counts.
    if (seekTarget) return *seekTarget;
    if (!source || phase_ == Phase::Loading) return inPoint();
    if (phase_ == Phase::Ended) return outPoint();
    return std::clamp(source->position(), 0.0, outPoint());
}

// MARK: Loading

void MediaPlayback::load(const std::optional<QString> &path, bool now)
{
    if (!path || !QFileInfo::exists(*path)) { fail(QStringLiteral("The file is missing.")); return; }
    if (!isStill()) { open(*path, item_.kind == MediaItem::Kind::Audio); return; }
    const QString p = *path;
    const auto shown = [this](const QImage &i) {
        if (stopped) return;
        if (i.isNull()) { fail(QStringLiteral("The file is damaged or in a format Amvon cannot play.")); return; }
        show(i);
    };
    if (now) shown(stills::load(p));
    else QThreadPool::globalInstance()->start([self = QPointer(this), p, shown] { const QImage i = stills::load(p); QMetaObject::invokeMethod(qApp, [self, i, shown] { if (self) shown(i); }, Qt::QueuedConnection); });
    static const QStringList moving = {QStringLiteral("gif"), QStringLiteral("webp")};
    if (moving.contains(QFileInfo(p).suffix().toLower()))
        QThreadPool::globalInstance()->start([self = QPointer(this), p] { const auto a = stills::animation(p); if (!a.frames.isEmpty()) QMetaObject::invokeMethod(qApp, [self, a] { if (self) self->showAnimation(a); }, Qt::QueuedConnection); });
}
void MediaPlayback::show(const QImage &i)
{
    feed->setStill(i);
    setPhase(wantsPlay ? Phase::Playing : Phase::Paused);
    armStill();
    if (!frames.frames.isEmpty() && phase_ == Phase::Playing) frameTimer.start(frames.delays[frame]);
}
void MediaPlayback::showAnimation(const stills::Animation &a)
{
    if (stopped) return;
    frames = a; frame = 0;
    if (phase_ == Phase::Playing) frameTimer.start(a.delays.first());
}
/// `keeps`: sound, kept whole in memory if it is not too long.
void MediaPlayback::open(const QString &path, bool keeps)
{
    if (keeps) {
        auto s = std::make_unique<ClipSource>(mixer);
        connect(s.get(), &ClipSource::tooLong, this, [this, path] { if (!stopped) open(path, false); }, Qt::QueuedConnection);
        source = std::move(s);
    } else source = std::make_unique<ReelSource>(feed, mixer, item_.kind == MediaItem::Kind::Video);
    connect(source.get(), &Source::opened, this, [this](double d) {
        if (stopped) return;
        const bool first = !duration_;
        duration_ = d;
        applyPart();
        if (first) { const double from = seekTarget.value_or(inPoint()); source->seek(from, true); lastPosition = from - 0.001; }
        if (onChange) onChange();
    });
    connect(source.get(), &Source::ready, this, [this] {
        if (stopped) return;
        seekTarget.reset(); isReady = true;
        if (phase_ != Phase::Loading) return;
        turns = source->turns();
        if (wantsPlay) source->run(true);
        setPhase(wantsPlay ? Phase::Playing : Phase::Paused);
    });
    connect(source.get(), &Source::failed, this, [this] { fail(QStringLiteral("The file is damaged or in a format Amvon cannot play.")); });
    source->setDevice(device_);
    source->open(path);
    applyGain();
    source->fade(fadeFrom, fadeTo, fadeSeconds);
}
void MediaPlayback::applyPart()
{
    if (!duration_ || !source) return;
    Source::Part p;
    p.in = inPoint(); p.out = outPoint();
    const auto s = item_.settings();
    p.times = mode() != PlaybackMode::Loop ? std::optional(1) : s.loopCount ? std::optional(std::max(1, *s.loopCount)) : std::nullopt;
    // The dissolve may not take more than half of the part that loops.
    p.overlap = p.times == std::optional(1) ? 0 : std::min(std::max(0.0, s.softLoop), (p.out - p.in) / 2);
    if (p == part) return;
    part = p;
    source->setPart(p);
}

// MARK: Transport

void MediaPlayback::play()
{
    wantsPlay = true;
    if (phase_ == Phase::Paused) {
        if (isStill()) { if (stillLeft) stillEnds = hostNow() + *stillLeft; setPhase(Phase::Playing); if (!frames.frames.isEmpty()) frameTimer.start(frames.delays[frame]); return; }
        if (position() >= outPoint() - 0.05) { source->seek(inPoint(), true); lastPosition = inPoint() - 0.001; turns = 0; offeredNext = false; }
        source->run(true);
        setPhase(Phase::Playing);
    } else if (phase_ == Phase::Ended) {
        offeredNext = false; lastPosition = inPoint() - 0.001; turns = 0;
        if (isStill()) { setPhase(Phase::Playing); armStill(); return; }
        source->seek(inPoint(), true);
        source->run(true);
        setPhase(Phase::Playing);
    }
}
void MediaPlayback::pause()
{
    wantsPlay = false;
    if (phase_ != Phase::Playing) return;
    if (isStill()) { if (stillEnds) stillLeft = std::max(0.1, *stillEnds - hostNow()); stillEnds.reset(); frameTimer.stop(); }
    else source->run(false);
    setPhase(Phase::Paused);
}
void MediaPlayback::seek(double t)
{
    if (isStill()) return;
    t = std::min(std::max(t, 0.0), duration_ ? std::max(0.0, *duration_ - 0.02) : t);
    offeredNext = false; lastPosition = t - 0.001;
    if (phase_ == Phase::Loading || !source || !duration_) { seekTarget = t; if (duration_ && source) source->seek(t, false); return; }
    if (phase_ == Phase::Failed) return;
    if (phase_ == Phase::Ended) { source->run(false); setPhase(Phase::Paused); }
    source->seek(t, false);
}
void MediaPlayback::stop()
{
    if (stopped) return;
    stopped = true;
    frameTimer.stop();
    if (source) { source->disconnect(this); source->close(); }
}
void MediaPlayback::update(const MediaItem &i)
{
    const MediaItem old = std::exchange(item_, i);
    feed->update(i);
    applyGain();
    const auto a = old.settings(), b = i.settings();
    if (old.inPoint == i.inPoint && old.outPoint == i.outPoint && old.playback == i.playback && a.softLoop == b.softLoop && a.loopCount == b.loopCount && a.stillDuration == b.stillDuration) return;
    offeredNext = false;
    if (isStill()) armStill(); else applyPart();
}
void MediaPlayback::fade(std::optional<double> from, double to, double seconds)
{
    ++fades_;
    fadeFrom = from ? *from : fadeLevel(); fadeTo = to; fadeSeconds = seconds > 0.01 ? seconds : 0;
    if (source) source->fade(from, to, fadeSeconds);
}

// MARK: Clock

void MediaPlayback::tick(double now)
{
    if (phase_ != Phase::Playing || stopped) return;
    // What is called from here may end everything, this playback too.
    const QPointer self(this);
    if (isStill()) {
        if (stillEnds && now >= *stillEnds) { stillEnds.reset(); const bool taken = onEnd && onEnd(false); if (self && !stopped && !taken) setPhase(Phase::Ended); }
        return;
    }
    if (!source || !duration_) return;
    const int t = source->turns();
    const bool over = source->isAtEnd();
    const double end = outPoint(), p = over ? end : position();
    if (t != turns) {
        turns = t;
        cross(lastPosition, end + 0.001);
        if (!self || stopped || phase_ != Phase::Playing) return;
        lastPosition = inPoint() - 0.001;
    }
    if (p > lastPosition) { const double from = std::exchange(lastPosition, p); cross(from, p); }
    if (!self || stopped || phase_ != Phase::Playing) return;
    if (!over && mode() == PlaybackMode::Next && !offeredNext && end - p <= std::min(lead ? lead() : 0, (end - inPoint()) / 2)) {
        offeredNext = true;
        if (onEnd && onEnd(true)) return;
        if (!self || stopped || phase_ != Phase::Playing) return;
    }
    if (over) { setPhase(Phase::Ended); if (self && onEnd) onEnd(false); }
}
void MediaPlayback::cross(double a, double b)
{
    if (b - a >= 1) return;
    auto all = item_.settings().markers;
    std::sort(all.begin(), all.end(), [](const auto &x, const auto &y) { return x.time < y.time; });
    const QPointer self(this);
    for (const auto &m : std::as_const(all)) if (m.time > a && m.time <= b && onMarker) { onMarker(m); if (!self) return; }
}
void MediaPlayback::armStill()
{
    stillLeft = mode() == PlaybackMode::Next ? std::optional(std::max(0.5, item_.settings().stillDuration.value_or(10))) : std::nullopt;
    stillEnds = phase_ == Phase::Playing && stillLeft ? std::optional(hostNow() + *stillLeft) : std::nullopt;
}

} // namespace amvon
