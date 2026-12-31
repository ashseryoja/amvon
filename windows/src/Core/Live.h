#pragma once
#include "Documents.h"
#include "SlideActions.h"

namespace amvon {

class AppContext;

struct LiveSlide {
    QString document;      ///< path of the presentation; empty for slides from elsewhere
    QString cueID;
    ProSlide slide;
    QString groupName;
    int index = 0, total = 1;
    std::optional<ProSlide> next;
    QUuid stamp = QUuid::createUuid();
    /// On-click builds that have already run. Changing it does not make a new slide.
    int buildStep = 0;
    /// The words are fitted into the style of the screen: verses are longer than the lines of a song. `nextFits`: the same for `next`.
    bool fits = false, nextFits = false;
    bool operator==(const LiveSlide &) const = default;
};
/// A timer shown over the slides by itself. Its slide is tied to that timer already, so only `timerText` changes while it runs.
struct LiveTimer {
    QUuid id;
    ProSlide slide;
    Transition transition;
    bool operator==(const LiveTimer &) const = default;
};
struct LiveMedia {
    MediaItem item;
    QUuid stamp = QUuid::createUuid();
    bool operator==(const LiveMedia &) const = default;
};

/// What is on air right now. Outputs, previews and stage screens only observe this.
/// Every value has a signal of its own, sent at once and only when it is different. `settled` comes once after a burst of changes, when all of them are in place: outputs draw then.
class LiveState : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(bool audienceEnabled READ audienceEnabled WRITE setAudienceEnabled NOTIFY audienceEnabledChanged)
    Q_PROPERTY(bool stageEnabled READ stageEnabled WRITE setStageEnabled NOTIFY stageEnabledChanged)
    Q_PROPERTY(bool isRecording READ isRecording WRITE setRecording NOTIFY isRecordingChanged)
    Q_PROPERTY(QString timecode READ timecode WRITE setTimecode NOTIFY timecodeChanged)
    Q_PROPERTY(QString slideDocument READ slideDocument NOTIFY slideChanged)
    Q_PROPERTY(QString slideCue READ slideCue NOTIFY slideChanged)
    Q_PROPERTY(int slideIndex READ slideIndex NOTIFY slideChanged)
    /// For places without the slides themselves: “Lanterns”, and “Chorus, 2 of 5”. Empty when there is none.
    Q_PROPERTY(QString slideTitle READ slideTitle NOTIFY slideChanged)
    Q_PROPERTY(QString slidePlace READ slidePlace NOTIFY slideChanged)
    Q_PROPERTY(QString lookID READ lookText NOTIFY lookChanged)
    /// Names of the layers with something on them, as in files: "slide", "media"… For the clear buttons.
    Q_PROPERTY(QStringList activeLayers READ activeLayers NOTIFY activeLayersChanged)
public:
    explicit LiveState(QObject *parent = nullptr);

#define AMVON_LIVE(Type, name, Set, signal) \
public: \
    const Type &name() const { return name##_; } \
    void Set(const Type &v) { if (v == name##_) return; name##_ = v; emit signal(); touch(); } \
private: \
    Type name##_{};

    AMVON_LIVE(std::optional<LiveSlide>, slide, setSlide, slideChanged)
    AMVON_LIVE(std::optional<LiveSlide>, announcement, setAnnouncement, announcementChanged)
    /// The picture or video that belongs to the announcements. It lies right under their slide and leaves with it, so the background of the main slides goes on undisturbed.
    AMVON_LIVE(std::optional<LiveMedia>, announcementMedia, setAnnouncementMedia, announcementMediaChanged)
    AMVON_LIVE(std::optional<LiveMedia>, media, setMedia, mediaChanged)
    AMVON_LIVE(std::optional<LiveMedia>, audio, setAudio, audioChanged)
    AMVON_LIVE(std::optional<QUuid>, videoInput, setVideoInput, videoInputChanged)
    AMVON_LIVE(QList<QUuid>, props, setProps, propsChanged)
    AMVON_LIVE(std::optional<LiveTimer>, shownTimer, setShownTimer, shownTimerChanged)
    /// How Bible verses look on every screen: boxes “Verse” and “Reference”. Nothing: they follow the style of each screen.
    AMVON_LIVE(std::optional<ProSlide>, scriptureLook, setScriptureLook, scriptureLookChanged)
    AMVON_LIVE(QUuid, look, setLook, lookChanged)
    /// The live Look with changes that were not saved to its preset. Counts only while `look` points at that preset.
    AMVON_LIVE(std::optional<LookSpec>, editedLook, setEditedLook, lookChanged)
    AMVON_LIVE(bool, audienceEnabled, setAudienceEnabled, audienceEnabledChanged)
    AMVON_LIVE(bool, stageEnabled, setStageEnabled, stageEnabledChanged)
    AMVON_LIVE(bool, isRecording, setRecording, isRecordingChanged)
    AMVON_LIVE(Transition, slideTransition, setSlideTransition, transitionsChanged)
    AMVON_LIVE(Transition, mediaTransition, setMediaTransition, transitionsChanged)
    // Below: values that tick. They do not count for `settled`.
#undef AMVON_LIVE
#define AMVON_TICK(Type, name, Set, signal) \
public: \
    const Type &name() const { return name##_; } \
    void Set(const Type &v) { if (v == name##_) return; name##_ = v; emit signal(); } \
private: \
    Type name##_{};
    /// Display strings published by their owners: timer → text, plus countdowns and timecode.
    using Texts = QHash<QUuid, QString>;
    using Seconds = QHash<QUuid, double>;
    using Colors = QHash<QUuid, ProColor>;
    AMVON_TICK(Texts, timerText, setTimerText, timersTicked)
    /// The seconds behind `timerText`, for texts with a time format of their own: whole ones, or tenths while something on air shows them.
    AMVON_TICK(Seconds, timerSeconds, setTimerSeconds, timersTicked)
    /// Colour a timer asks for near its end or past it. No entry means the text keeps its own colour.
    AMVON_TICK(Colors, timerColor, setTimerColor, timersTicked)
    AMVON_TICK(std::optional<double>, videoRemaining, setVideoRemaining, remainingChanged)
    AMVON_TICK(std::optional<double>, audioRemaining, setAudioRemaining, remainingChanged)
    AMVON_TICK(QString, timecode, setTimecode, timecodeChanged)
#undef AMVON_TICK

public:
    bool isActive(OutputLayer l) const;
    void clear(OutputLayer l);
    QStringList activeLayers() const;
    QString slideDocument() const { return slide_ ? slide_->document : QString(); }
    QString slideCue() const { return slide_ ? slide_->cueID : QString(); }
    int slideIndex() const { return slide_ ? slide_->index : -1; }
    QString slideTitle() const;
    QString slidePlace() const;
    QString lookText() const { return text(look_); }
signals:
    void slideChanged();
    void announcementChanged();
    void announcementMediaChanged();
    void mediaChanged();
    void audioChanged();
    void videoInputChanged();
    void propsChanged();
    void shownTimerChanged();
    void scriptureLookChanged();
    void lookChanged();
    void audienceEnabledChanged();
    void stageEnabledChanged();
    void isRecordingChanged();
    void transitionsChanged();
    void timersTicked();
    void remainingChanged();
    void timecodeChanged();
    void activeLayersChanged();
    void settled();
private:
    void touch();
    bool waiting = false;
    QStringList layersBefore;
};

/// Runs commands. Core handles the ones that only change LiveState; modules add handlers for the rest.
class CommandCenter : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
public:
    /// True when the handler took care of the command.
    using Handler = std::function<bool(const Command &)>;
    explicit CommandCenter(AppContext *c);
    void add(Handler h) { handlers.append(std::move(h)); }
    bool run(const Command &c);
    /// For QML: `App.commands.perform({clear: {_0: "slide"}})`, the form commands have in files.
    Q_INVOKABLE bool perform(const QJsonObject &command);
    /// Puts a slide on air and runs its other actions. `position` picks one occurrence when an arrangement repeats a group.
    /// The presentation says which layer its slides go to; `asAnnouncement` decides otherwise for this once.
    bool show(const QString &cue, PresentationDocument *doc, std::optional<int> position = {}, std::optional<bool> asAnnouncement = {});
    /// The next or previous slide of `doc` on one of the two layers of slides, counted from the one that is there. False at the end.
    bool step(int direction, PresentationDocument *doc, bool asAnnouncement);
    /// True while a media command comes from a slide of the announcements: its picture then goes to their layer.
    bool isAnnouncing() const { return announcing; }
    template<class F> auto announce(F f) { struct Back { bool &b; bool was; ~Back() { b = was; } } back{announcing, announcing}; announcing = true; return f(); }
signals:
    /// Every command that was run, for example to record a timeline.
    void performed(const amvon::Command &command);
private:
    bool step(int direction);
    AppContext *context;
    QList<Handler> handlers;
    int depth = 0;
    bool announcing = false;
};

} // namespace amvon
