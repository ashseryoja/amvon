#pragma once
#include "Automation/AutomationModel.h"
#include "Automation/Timeline/SoundLook.h"
#include "Core/RowList.h"
#include <QColor>
#include <QPointer>
#include <QQuickPaintedItem>
#include <QSet>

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
    Q_PROPERTY(bool isPlaying READ isPlaying NOTIFY playingChanged)
    Q_PROPERTY(bool isRecording READ isRecording NOTIFY playingChanged)
    Q_PROPERTY(bool canPlay READ canPlay NOTIFY playingChanged)
    Q_PROPERTY(double position READ position NOTIFY positionChanged)
    Q_PROPERTY(QString positionText READ positionText NOTIFY positionChanged)
    Q_PROPERTY(amvon::RowList *cues READ cueRows CONSTANT)
    Q_PROPERTY(QString countText READ countText NOTIFY selectionChanged)
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY selectionChanged)
    /// The only chosen cue, or nothing.
    Q_PROPERTY(QString chosen READ chosen NOTIFY selectionChanged)
    /// How far the chosen cues are being dragged, in seconds.
    Q_PROPERTY(double dragged READ draggedBy NOTIFY draggedChanged)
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
    bool isPlaying() const { return player().isPlaying(); }
    bool isRecording() const { return player().isRecording(); }
    bool canPlay() const { return end() > 0 || isRecording(); }
    double position() const { return player().position(); }
    QString positionText() const { return time(position()); }
    RowList *cueRows() { return &rows; }
    QString countText() const;
    bool hasSelection() const { return !selected.isEmpty(); }
    QString chosen() const { return selected.size() == 1 ? selected.begin()->toString(QUuid::WithoutBraces) : QString(); }
    double draggedBy() const { return dragged; }
    const QList<float> &peaks() const { return wave; }

    /// [{path, title, library, hasTimeline, isOpen}]
    Q_INVOKABLE QVariantList presentations(const QString &search) const;
    Q_INVOKABLE void open(const QString &path) { player().open(path); }
    Q_INVOKABLE void openOther();
    /// [{name, items: [{id, name}]}]: the audio of the workspace.
    Q_INVOKABLE QVariantList sounds() const;
    Q_INVOKABLE void useSound(const QString &id);
    Q_INVOKABLE void useFile(const QUrl &file);
    Q_INVOKABLE void removeSound() { player().edit(QStringLiteral("Remove sound"), [](Timeline &t) { t.audio.reset(); t.audioLength.reset(); }); }

    Q_INVOKABLE void toggle() { if (isPlaying()) player().pause(); else if (canPlay()) player().play(); }
    Q_INVOKABLE void toggleLoop() { player().edit(QStringLiteral("Loop"), [](Timeline &t) { t.loops = !t.loops; }); }
    Q_INVOKABLE void toggleRecording() { player().setRecording(!isRecording()); }
    Q_INVOKABLE void seek(double s) { player().seek(s); }
    /// False when it cannot be read as timecode.
    Q_INVOKABLE bool setStart(const QString &text);
    Q_INVOKABLE void undo() { player().undo(); }
    Q_INVOKABLE void redo() { player().redo(); }

    /// `adds`: Ctrl, `extends`: Shift.
    Q_INVOKABLE void pick(const QString &id, bool adds, bool extends);
    Q_INVOKABLE void pickNothing() { setSelected({}); }
    Q_INVOKABLE void step(int by);
    Q_INVOKABLE void remove();
    /// Moves the chosen cues by so many seconds, for now only on the screen.
    Q_INVOKABLE void drag(const QString &id, double by);
    Q_INVOKABLE void drop();
    Q_INVOKABLE void add(const QVariant &command);
    Q_INVOKABLE void setCommand(const QString &id, const QVariant &command);
    /// False when it cannot be read as a time.
    Q_INVOKABLE bool setTime(const QString &id, const QString &text);
    Q_INVOKABLE void playFrom(const QString &id);

    /// "1:15.50"
    Q_INVOKABLE static QString time(double seconds);
    /// Reads `75.5`, `1:15.5` or `1:02:03`.
    static std::optional<double> seconds(const QString &text);
signals:
    void changed();
    void playingChanged();
    void positionChanged();
    void selectionChanged();
    void draggedChanged();
    void waveChanged();
    /// Something went wrong that has to be read.
    void problem(const QString &text);
private:
    TimelinePlayer &player() const { return model->player; }
    const std::optional<Timeline> &line() const { return player().timeline(); }
    void update();
    void setSelected(const QSet<QUuid> &s);
    void useSound(const MediaItem &item);
    void lookAtSound();
    AutomationModel *model;
    RowList rows{{"time", "timeText", "command", "title", "symbol", "isSlide", "label", "tint", "room", "isChosen"}};
    QSet<QUuid> selected;
    double dragged = 0;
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
