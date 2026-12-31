#pragma once
#include "ActionRecorder.h"
#include "Core/DayTime.h"
#include "Core/Undo.h"
#include <QSet>
#include <QTimer>

namespace amvon {

struct TimelineCue {
    QUuid id = QUuid::createUuid();
    double time = 0;
    Command command;
    /// Which occurrence of a slide, when an arrangement repeats its group.
    std::optional<int> position;
    bool isSlide() const { return command.kind == Command::Kind::Slide; }
    template<class V, class S> static void fields(V &v, S &s) { v("id", s.id); v("time", s.time); v("command", s.command); v("position", s.position); }
    bool operator==(const TimelineCue &) const = default;
};
struct Timeline {
    QUuid id = QUuid::createUuid();
    /// Path of the presentation, relative to the workspace when it is inside; its own identifier finds it again after a rename.
    QString path, presentationID;
    QList<TimelineCue> cues;
    std::optional<MediaItem> audio;
    std::optional<double> audioLength, length;
    bool loops = false, followsTimecode = false;
    double timecodeStart = 0;
    /// Where it ends: as set, or after the sound and the last cue.
    double end() const;
    /// How far the pointer and new cues can go: past the end, so that something can still be added there.
    double reach() const { return std::max(10.0, end() * 1.05 + 2); }
    bool isEmpty() const { return cues.isEmpty() && !audio && !followsTimecode; }
    const TimelineCue *cue(const QUuid &id) const { for (const auto &c : cues) if (c.id == id) return &c; return nullptr; }
    template<class V, class S> static void fields(V &v, S &s)
    {
        v("id", s.id); v("path", s.path); v("presentationID", s.presentationID); v("cues", s.cues); v("audio", s.audio); v("audioLength", s.audioLength); v("length", s.length);
        v("loops", s.loops); v("followsTimecode", s.followsTimecode); v("timecodeStart", s.timecodeStart);
    }
    bool operator==(const Timeline &) const = default;
};

/// Timelines of all presentations, kept in the workspace so `.pro` files stay as they are.
class TimelineLibrary {
public:
    explicit TimelineLibrary(Workspace *ws) : store(*ws, QStringLiteral("timelines")), ws(ws) {}
    Store<Timeline> store;
    QString key(const QString &file) const;
    QString file(const Timeline &t) const;
    static QString nameOf(const QString &file);
    std::optional<Timeline> find(const QString &file, const QString &presentationID);
    void save(const Timeline &t);
private:
    Workspace *ws;
};

/// Plays one timeline at a time.
class TimelinePlayer : public QObject {
    Q_OBJECT
public:
    TimelinePlayer(AppContext *c, ActionRecorder *recorder, QObject *parent = nullptr);
    TimelineLibrary library;
    UndoHub undo;
    const std::optional<Timeline> &timeline() const { return line; }
    bool isPlaying() const { return playing; }
    bool isFollowing() const { return following; }
    bool isRecording() const { return recording; }
    double position() const { return at; }
    /// Seconds there is room for on the strip: a recording goes on past the end.
    double span() const { return room; }
    void setRecording(bool on);
    /// Replaced in tests so time can be moved by hand.
    std::function<double()> now = &steadySeconds;
    bool usesTimer = true;

    PresentationDocument *document() const;
    void open(const QString &file);
    /// `key`: what is stepped or typed; the same one again at once is still the same step of undo.
    void edit(const QString &name, const std::function<void(Timeline &)> &change, const QString &key = {});
    void add(const Command &c, double time);
    void changeCue(const QUuid &id, const QString &name, const std::function<void(TimelineCue &)> &change, const QString &key = {});
    void move(const QSet<QUuid> &ids, double seconds);
    void remove(const QSet<QUuid> &ids);
    /// The sound that plays along: it runs once from its beginning, whatever the bin says about the file.
    void setSound(const std::optional<MediaItem> &item, std::optional<double> length = std::nullopt);

    bool handle(const QString &file, bool play);
    void play();
    void pause();
    void seek(double to);
    void tick();
    /// Follows outside time: jumps when it jumps, waits when it stops.
    void follow(std::optional<double> time);
signals:
    void timelineChanged();
    void playingChanged();
    void positionChanged();
    void spanChanged();
    /// It was put somewhere instead of running there.
    void jumped();
private:
    void show(const Timeline &t);
    void take(const Timeline &t);
    void reload();
    void stretch();
    void record(const ActionRecorder::Action &a);
    void setPosition(double p);
    void begin();
    void catchUp();
    void run(const QList<TimelineCue> &cues);
    bool ownsAudio() const;
    void startAudio();
    void stopAudio();
    AppContext *context;
    ActionRecorder *recorder;
    std::optional<Timeline> line;
    bool playing = false, following = false, recording = false, audioStarted = false;
    double at = 0, room = 10;
    struct { double time = 0, when = 0; } anchor;
    /// Cues before this time have run or were skipped.
    double fired = 0;
    QTimer timer;
};

} // namespace amvon
