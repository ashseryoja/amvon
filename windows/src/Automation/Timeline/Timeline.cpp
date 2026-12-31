#include "Timeline.h"
#include <QDir>
#include <QFileInfo>
#include <algorithm>
#include <cmath>

namespace amvon {

using K = Command::Kind;

double Timeline::end() const
{
    if (length) return *length;
    double last = -2;
    for (const auto &c : cues) last = std::max(last, c.time);
    return std::max({audioLength.value_or(0), last + 2, 0.0});
}

// MARK: All of them

QString TimelineLibrary::key(const QString &file) const
{
    const auto p = files::standard(file), root = files::standard(ws->root) + u'/';
    return p.startsWith(root, Qt::CaseInsensitive) ? p.mid(root.size()) : p;
}
QString TimelineLibrary::file(const Timeline &t) const
{
    // An absolute path may come from another computer.
    return files::standard(t.path.startsWith(u'/') || QDir::isAbsolutePath(t.path) ? ws->locate(t.path) : ws->root + u'/' + t.path);
}
QString TimelineLibrary::nameOf(const QString &file) { return QFileInfo(file).completeBaseName(); }
std::optional<Timeline> TimelineLibrary::find(const QString &path, const QString &id)
{
    for (const auto &t : store.items()) if (files::same(file(t), path)) return t;
    // Renamed or moved: the old file is gone and the identifier inside is the same.
    if (id.isEmpty()) return std::nullopt;
    for (const auto &t : store.items()) {
        if (!sameID(t.presentationID, id) || QFileInfo::exists(file(t))) continue;
        store.editItem(t.id, [&](Timeline &x) { x.path = key(path); });
        return find(path, {});
    }
    return std::nullopt;
}
void TimelineLibrary::save(const Timeline &t)
{
    store.edit([&](auto &l) {
        const auto i = std::find_if(l.begin(), l.end(), [&](const auto &x) { return x.id == t.id; });
        if (i == l.end()) { if (!t.isEmpty()) l.append(t); }
        else if (t.isEmpty()) l.erase(i);
        else *i = t;
    });
}

// MARK: Choosing and editing

TimelinePlayer::TimelinePlayer(AppContext *c, ActionRecorder *r, QObject *parent) : QObject(parent), library(c->workspace()), context(c), recorder(r)
{
    timer.setTimerType(Qt::PreciseTimer);
    timer.setInterval(16);
    connect(&timer, &QTimer::timeout, this, &TimelinePlayer::tick);
    r->recorded = [this](const ActionRecorder::Action &a) { record(a); };
    connect(&library.store, &StoreBase::replaced, this, &TimelinePlayer::reload);
    connect(c->commands(), &CommandCenter::performed, this, [this](const Command &x) {
        if (!playing || recorder->isMuted) return;
        if (x.kind == K::ClearAll) pause();
        else if (x.kind == K::ClearGroup) { const auto *g = context->workspace()->clearGroups.find(x.id); if (g && g->stopsTimelines) pause(); }
    });
}
/// The list was brought back from a backup: what is open goes on with the timeline from there.
void TimelinePlayer::reload()
{
    if (!line) return;
    const auto file = library.file(*line);
    pause();
    line.reset();
    open(file);
    emit timelineChanged();
    emit undoChanged();
}
PresentationDocument *TimelinePlayer::document() const { return line ? context->documents()->document(library.file(*line)) : nullptr; }
void TimelinePlayer::open(const QString &file)
{
    auto *d = context->documents()->document(file);
    if (!d || (line && files::same(library.file(*line), d->path()))) return;
    pause();
    setRecording(false);
    undone.clear();
    redone.clear();
    setPosition(0);
    fired = 0;
    auto t = library.find(d->path(), d->content().id());
    if (!t) { t.emplace(); t->path = library.key(d->path()); t->presentationID = d->content().id(); }
    line = t;
    emit timelineChanged();
    emit undoChanged();
}
void TimelinePlayer::edit(const QString &name, const std::function<void(Timeline &)> &change)
{
    if (!line) return;
    auto t = *line;
    change(t);
    std::stable_sort(t.cues.begin(), t.cues.end(), [](const auto &a, const auto &b) { return a.time < b.time; });
    if (t == *line) return;
    undone.append({*line, name});
    if (undone.size() > 200) undone.removeFirst();
    redone.clear();
    apply(t);
    emit undoChanged();
}
void TimelinePlayer::apply(const Timeline &t)
{
    const bool other = line->audio != t.audio;
    line = t;
    library.save(t);
    if (other && playing) { stopAudio(); startAudio(); }
    emit timelineChanged();
}
void TimelinePlayer::undo()
{
    if (undone.isEmpty() || !line) return;
    const auto v = undone.takeLast();
    redone.append({*line, v.name});
    apply(v.line);
    emit undoChanged();
}
void TimelinePlayer::redo()
{
    if (redone.isEmpty() || !line) return;
    const auto v = redone.takeLast();
    undone.append({*line, v.name});
    apply(v.line);
    emit undoChanged();
}
void TimelinePlayer::setRecording(bool on)
{
    if (on == recording) return;
    recorder->flush(); // what was done before belongs to how it was
    recording = on;
    emit playingChanged();
}
void TimelinePlayer::record(const ActionRecorder::Action &a)
{
    if (!recording || !line || a.command.kind == K::Timeline) return;
    edit(QStringLiteral("Record"), [&](Timeline &t) { TimelineCue c; c.time = at; c.command = a.command; c.position = a.position; t.cues.append(c); });
}

// MARK: Transport

bool TimelinePlayer::handle(const QString &path, bool on)
{
    const auto file = context->workspace()->locate(path);
    if (!on) {
        if (!line || !files::same(library.file(*line), file)) return false;
        pause();
        return true;
    }
    auto *d = context->documents()->document(file);
    if (!d) return false;
    const auto t = library.find(d->path(), d->content().id());
    if (!t || (t->cues.isEmpty() && !t->audio)) return false;
    open(d->path());
    play();
    return true;
}
void TimelinePlayer::setPosition(double p)
{
    if (p == at) return;
    at = p;
    emit positionChanged();
}
void TimelinePlayer::play()
{
    if (!line || playing || !(line->end() > 0 || recording)) return;
    if (at >= line->end() && !recording) setPosition(0);
    begin();
    startAudio();
    tick();
}
void TimelinePlayer::begin()
{
    anchor = {at, now()};
    playing = true;
    fired = at;
    emit playingChanged();
    catchUp();
    if (usesTimer && playing) timer.start();
}
void TimelinePlayer::pause()
{
    if (!playing) return;
    timer.stop();
    playing = false;
    following = false;
    stopAudio();
    emit playingChanged();
}
void TimelinePlayer::seek(double to)
{
    if (!line) return;
    setPosition(std::max(0.0, recording ? to : std::min(to, line->end())));
    fired = at;
    if (!playing) return;
    anchor = {at, now()};
    catchUp();
    if (!following || audioStarted) { stopAudio(); startAudio(); }
}
void TimelinePlayer::tick()
{
    if (!playing || !line) return;
    double p = anchor.time + now() - anchor.when;
    // The sound is the clock people hear, so cues follow it rather than the computer's clock.
    if (audioStarted && ownsAudio() && context->playback) {
        if (const auto s = context->playback->playback(OutputLayer::Audio); s && s->isPlaying && std::abs(s->position - p) < 1.5) { p = std::max(at, s->position); anchor = {p, now()}; }
    }
    setPosition(p);
    QList<TimelineCue> due;
    for (const auto &c : line->cues) if (c.time >= fired && c.time < p) due.append(c);
    fired = std::max(fired, p);
    const auto id = line->id;
    const auto isOver = [&] { return !playing || !line || line->id != id; }; // a cue may stop this timeline or start another
    run(due);
    if (isOver() || recording || following || p < line->end()) return;
    due.clear();
    for (const auto &c : line->cues) if (c.time >= fired) due.append(c);
    run(due);
    if (isOver()) return;
    if (line->loops) {
        setPosition(0);
        fired = 0;
        anchor = {0, now()};
        stopAudio();
        startAudio();
    } else {
        pause();
        setPosition(line->end());
    }
}
/// Shows the slide that belongs here when playing starts in the middle.
void TimelinePlayer::catchUp()
{
    if (at <= 0 || !line) return;
    const TimelineCue *last = nullptr;
    for (const auto &c : line->cues) if (c.isSlide() && c.time < at) last = &c;
    if (!last) return;
    for (const auto &on : {context->live()->slide(), context->live()->announcement()}) if (on && sameID(on->cueID, last->command.name) && (!last->position || on->index == *last->position)) return;
    run({*last});
}
void TimelinePlayer::run(const QList<TimelineCue> &cues)
{
    if (cues.isEmpty()) return;
    struct Mute { bool &b; bool was; explicit Mute(bool &b) : b(b), was(b) { b = true; } ~Mute() { b = was; } } mute(recorder->isMuted);
    auto *d = document();
    for (const auto &c : cues) {
        // Its own slides are found by identifier, so they survive a renamed file.
        if (c.isSlide() && d && d->content().cue(c.command.name)) context->commands()->show(c.command.name, d, c.position);
        else context->commands()->run(c.command);
    }
}
bool TimelinePlayer::ownsAudio() const { return line && line->audio && context->live()->audio() && context->live()->audio()->item.id == line->audio->id; }
void TimelinePlayer::startAudio()
{
    if (!line || !line->audio || (line->audioLength && at >= *line->audioLength)) return;
    auto a = *line->audio;
    a.playback = PlaybackMode::Stop;
    a.inPoint = at;
    // Not `Command::audio`: for a track that is also in the bin it would use the bin's start, end and repeat.
    context->live()->setAudio(LiveMedia{a});
    audioStarted = true;
}
void TimelinePlayer::stopAudio()
{
    if (!audioStarted) return;
    audioStarted = false;
    const bool was = std::exchange(recorder->isMuted, true);
    if (ownsAudio()) context->commands()->run(Command::clear(OutputLayer::Audio));
    recorder->isMuted = was;
}

// MARK: Timecode

void TimelinePlayer::follow(std::optional<double> time)
{
    if (!time) { if (following) pause(); return; }
    if ((playing && !following) || recording) return;
    const auto covers = [&](const Timeline &t) { return t.followsTimecode && *time >= t.timecodeStart && *time <= t.timecodeStart + t.end(); };
    // A whole show can run from one timecode: whichever timeline has this moment takes over.
    if (!line || !covers(*line)) {
        QString other;
        for (const auto &t : library.store.items()) if (covers(t) && QFileInfo::exists(library.file(t))) { other = library.file(t); break; }
        if (other.isEmpty()) { if (following) pause(); return; }
        open(other);
    }
    if (!line || !covers(*line)) return;
    const double to = *time - line->timecodeStart;
    if (!playing) {
        setPosition(to);
        following = true;
        begin();
        startAudio();
        tick();
        return;
    }
    const double off = to - (anchor.time + now() - anchor.when);
    if (std::abs(off) > 0.5) seek(to);
    else if (std::abs(off) > 0.02 && !audioStarted) anchor.time += off * 0.2;
}

} // namespace amvon
