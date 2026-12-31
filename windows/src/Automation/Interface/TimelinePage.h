#pragma once
#include "Automation/AutomationModel.h"
#include "Automation/Timeline/CueChoice.h"
#include "Automation/Timeline/SoundLook.h"
#include "Automation/Timeline/StripMath.h"
#include "Core/RowList.h"
#include <QColor>
#include <QPointer>
#include <QQuickPaintedItem>

namespace amvon {

/// The Timeline window: one timeline, what is chosen in it, and its sound.
class TimelinePage : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool hasTimeline READ hasTimeline NOTIFY changed)
    Q_PROPERTY(QString line READ lineID NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    /// The presentation in the main window, when it is another one.
    Q_PROPERTY(QString other READ other NOTIFY changed)
    Q_PROPERTY(QString audioName READ audioName NOTIFY changed)
    Q_PROPERTY(double audioLength READ audioLength NOTIFY changed)
    Q_PROPERTY(bool loops READ loops NOTIFY changed)
    Q_PROPERTY(bool follows READ follows WRITE setFollows NOTIFY changed)
    /// The timecode at which it begins.
    Q_PROPERTY(QString start READ start NOTIFY changed)
    Q_PROPERTY(double end READ end NOTIFY changed)
    Q_PROPERTY(QString endText READ endText NOTIFY changed)
    /// Seconds there is room for on the strip.
    Q_PROPERTY(double span READ span NOTIFY spanChanged)
    Q_PROPERTY(amvon::UndoHub *undo READ undo CONSTANT)
    Q_PROPERTY(bool isPlaying READ isPlaying NOTIFY playingChanged)
    Q_PROPERTY(bool isRecording READ isRecording NOTIFY playingChanged)
    Q_PROPERTY(bool canPlay READ canPlay NOTIFY playingChanged)
    Q_PROPERTY(double position READ position NOTIFY positionChanged)
    Q_PROPERTY(QString positionText READ positionText NOTIFY positionChanged)
    Q_PROPERTY(amvon::RowList *cues READ cueRows CONSTANT)
    Q_PROPERTY(QString countText READ countText NOTIFY selectionChanged)
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY selectionChanged)
    /// The cue a list scrolls to, or nothing.
    Q_PROPERTY(QString shown READ shownCue NOTIFY selectionChanged)
    /// How far the chosen cues are being dragged, in seconds.
    Q_PROPERTY(double dragged READ draggedBy NOTIFY draggedChanged)
    /// Where the cue under the pointer would land, in seconds and as "0:07.25"; empty while nothing is dragged.
    Q_PROPERTY(double landsAt READ landsAt NOTIFY draggedChanged)
    Q_PROPERTY(QString landing READ landing NOTIFY draggedChanged)
    /// "Delete" or "Delete 3 cues"
    Q_PROPERTY(QString deleteText READ deleteText NOTIFY selectionChanged)
public:
    explicit TimelinePage(QObject *parent = nullptr);
    bool hasTimeline() const { return line().has_value(); }
    QString lineID() const { return line() ? line()->id.toString(QUuid::WithoutBraces) : QString(); }
    QString name() const { return line() ? TimelineLibrary::nameOf(player().library.file(*line())) : QString(); }
    QString other() const;
    QString audioName() const { return line() && line()->audio ? line()->audio->name : QString(); }
    double audioLength() const { return line() ? line()->audioLength.value_or(0) : 0; }
    bool loops() const { return line() && line()->loops; }
    bool follows() const { return line() && line()->followsTimecode; }
    void setFollows(bool v) { player().edit(QStringLiteral("Follow timecode"), [&](Timeline &t) { t.followsTimecode = v; }); }
    QString start() const { return Timecode::fromTime(line() ? line()->timecodeStart : 0, Timecode::Rate::Video30).text(); }
    double end() const { return line() ? line()->end() : 0; }
    QString endText() const { return time(end()); }
    double span() const { return player().span(); }
    UndoHub *undo() const { return &player().undo; }
    bool isPlaying() const { return player().isPlaying(); }
    bool isRecording() const { return player().isRecording(); }
    bool canPlay() const { return end() > 0 || isRecording(); }
    double position() const { return player().position(); }
    QString positionText() const { return time(position()); }
    RowList *cueRows() { return &rows; }
    QString countText() const;
    bool hasSelection() const { return !choice.isEmpty(); }
    QString shownCue() const { return choice.shown() ? choice.shown()->toString(QUuid::WithoutBraces) : QString(); }
    double draggedBy() const { return dragged; }
    double landsAt() const { const auto *c = line() && !held.isNull() ? line()->cue(held) : nullptr; return c ? c->time + dragged : 0; }
    QString landing() const { return held.isNull() ? QString() : time(landsAt()); }
    QString deleteText() const { return choice.count() > 1 ? QStringLiteral("Delete %1 cues").arg(choice.count()) : QStringLiteral("Delete"); }
    const QList<float> &peaks() const { return wave; }

    /// [{path, title, library, hasTimeline, isOpen}]
    Q_INVOKABLE QVariantList presentations(const QString &search) const;
    Q_INVOKABLE void open(const QString &path) { player().open(path); }
    Q_INVOKABLE void openOther();
    /// [{name, items: [{id, name}]}]: the audio of the workspace.
    Q_INVOKABLE QVariantList sounds() const;
    Q_INVOKABLE void useSound(const QString &id);
    Q_INVOKABLE void useFile(const QUrl &file);
    Q_INVOKABLE void removeSound() { player().setSound(std::nullopt); }

    Q_INVOKABLE void toggle() { if (isPlaying()) player().pause(); else if (canPlay()) player().play(); }
    Q_INVOKABLE void toggleLoop() { player().edit(QStringLiteral("Loop"), [](Timeline &t) { t.loops = !t.loops; }); }
    Q_INVOKABLE void toggleRecording() { player().setRecording(!isRecording()); }
    Q_INVOKABLE void seek(double s) { player().seek(s); }
    Q_INVOKABLE void setStart(const QString &timecode);
    /// What was typed, written as timecode; nothing when it cannot be read.
    Q_INVOKABLE static QVariant timecode(const QString &text) { const auto c = Timecode::parse(text, Timecode::Rate::Video30); return c ? QVariant(c->text()) : QVariant(); }

    // How the strip is zoomed and follows the playhead, see `StripMath`.
    Q_INVOKABLE static double zoomed(double points, double by, double fitting) { return strip::zoomed(points, by, fitting); }
    Q_INVOKABLE static double keepingMiddle(double from, double width, double old, double now) { return strip::keepingMiddle(from, width, old, now); }
    /// Where it has to begin, or −1 when it can stay. `was` below zero: the playhead was put there.
    Q_INVOKABLE static double following(double x, double was, double from, double width) { return strip::following(x, was < 0 ? std::nullopt : std::optional(was), from, width).value_or(-1); }

    /// `adds`: Ctrl, `extends`: Shift.
    Q_INVOKABLE void pick(const QString &id, bool adds, bool extends);
    Q_INVOKABLE void pickAll() { choose([](auto &c, const auto &all) { c.chooseAll(all); }); }
    Q_INVOKABLE void pickNothing() { choose([](auto &c, const auto &) { c.clear(); }); }
    Q_INVOKABLE void step(int by, bool extends = false) { choose([&](auto &c, const auto &all) { c.step(by, extends, all); }); }
    Q_INVOKABLE void remove();
    /// Moves the chosen cues by so many seconds, for now only on the screen.
    Q_INVOKABLE void drag(const QString &id, double by);
    Q_INVOKABLE void drop();
    /// At this time, which is the one shown when the list of actions was opened.
    Q_INVOKABLE void add(const QVariant &command, double time);
    Q_INVOKABLE void setCommand(const QString &id, const QVariant &command);
    Q_INVOKABLE void setTime(const QString &id, double time);
    Q_INVOKABLE void playFrom(const QString &id);

    /// "1:15.50"
    Q_INVOKABLE static QString time(double seconds);
    /// Reads `75.5`, `1:15.5` or `1:02:03`.
    static std::optional<double> seconds(const QString &text);
    /// The same for a field: NaN when it cannot be read.
    Q_INVOKABLE static double read(const QString &text) { return seconds(text).value_or(qQNaN()); }
signals:
    void changed();
    void playingChanged();
    void positionChanged();
    void spanChanged();
    void jumped();
    void selectionChanged();
    void draggedChanged();
    void waveChanged();
private:
    TimelinePlayer &player() const { return model->player; }
    const std::optional<Timeline> &line() const { return player().timeline(); }
    void update();
    /// Changes what is chosen: `f(choice, all cues in their order)`.
    template<class F> void choose(F f) { auto next = choice; f(next, order()); setChoice(next); }
    void setChoice(const CueChoice &c);
    QList<QUuid> order() const { QList<QUuid> l; if (line()) for (const auto &c : line()->cues) l.append(c.id); return l; }
    void useSound(const MediaItem &item);
    void lookAtSound();
    AutomationModel *model;
    RowList rows{{"time", "timeText", "command", "title", "symbol", "isSlide", "label", "tint", "room", "isChosen"}};
    CueChoice choice;
    double dragged = 0;
    QUuid held;
    QUuid shown;
    QPointer<PresentationDocument> watched;
    QString waveOf;
    QList<float> wave;
    std::shared_ptr<void> looking, measuring;
};

/// What moves under the ruler is as wide as the song; these draw only the part that is seen.
class TrackArt : public QQuickPaintedItem {
    Q_OBJECT
    QML_ANONYMOUS
    /// The time at the left edge, in seconds, and points per second.
    Q_PROPERTY(double from MEMBER from NOTIFY changed)
    Q_PROPERTY(double perSecond MEMBER perSecond NOTIFY changed)
    Q_PROPERTY(QColor ink MEMBER ink NOTIFY changed)
public:
    explicit TrackArt(QQuickItem *parent = nullptr) : QQuickPaintedItem(parent) { connect(this, &TrackArt::changed, this, [this] { update(); }); }
signals:
    void changed();
protected:
    double from = 0, perSecond = 10;
    QColor ink;
};
class TimeRuler : public TrackArt {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QColor words MEMBER words NOTIFY changed)
    Q_PROPERTY(QFont font MEMBER font NOTIFY changed)
public:
    using TrackArt::TrackArt;
    void paint(QPainter *p) override;
    static QString label(double seconds, double step);
private:
    QColor words;
    QFont font;
};
class SoundWave : public TrackArt {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(amvon::TimelinePage *owner READ page WRITE setPage NOTIFY changed)
public:
    using TrackArt::TrackArt;
    TimelinePage *page() const { return source; }
    void setPage(TimelinePage *p) { if (p == source) return; source = p; if (p) connect(p, &TimelinePage::waveChanged, this, [this] { update(); }); emit changed(); }
    void paint(QPainter *p) override;
private:
    QPointer<TimelinePage> source;
};

} // namespace amvon
