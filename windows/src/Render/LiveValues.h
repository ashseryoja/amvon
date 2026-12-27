#pragma once
#include "Core/Feature.h"
#include "SlideRenderer.h"

namespace amvon {

struct LiveContent;

/// Values that change while on air, read from LiveState. Same rules as Sources/Render/LiveValues.swift.
class LiveValues {
public:
    explicit LiveValues(AppContext *c) : context(c) {}
    /// Text for an element that shows something live, in the element's own style. Nothing keeps the stored text. `in`: the slide it is on, for texts that repeat another element.
    std::optional<RichText> text(const ProElement &e, const ProSlide *in = nullptr) const;
    std::optional<QString> string(const WireMessage &link) const;
    /// The slide with the time of its timers written in, for pictures of it. ProPresenter leaves such texts empty.
    ProSlide withTimers(const ProSlide &s) const;
    /// Whether some text on this slide shows parts of a second of a timer.
    static bool showsTenths(const ProSlide &s);
    /// Hidden objects stay hidden; others follow their conditions, if they have any.
    bool isVisible(const ProElement &e, const ProSlide *in = nullptr) const;
    /// Changes whenever the slide has to be drawn again.
    QStringList signature(const ProSlide &s) const;
    /// "4:05", "1:02:03".
    static QString duration(double seconds);
    /// The words of a slide in reading order. Boxes are stored back to front, which says nothing about their place.
    static QString words(const ProSlide &s);
    /// The time of day as the user's system writes it.
    static QString clock();
    /// Everything an object shows right now, ready to be drawn elsewhere (`SlideParts.h`).
    LiveContent content(const ProElement &e, const ProSlide &in) const;
    /// Whether something on this slide changes with the time alone, without any signal of `LiveState`: clocks, and conditions about what runs.
    static bool followsClock(const ProSlide &s);
private:
    /// Another element of the same slide, by identifier first and then by name.
    static std::optional<ProElement> other(const QString &id, const QString &name, const ProSlide &in);
    std::optional<QUuid> timer(const WireMessage &m) const;
    std::optional<QUuid> timer(const QString &id, const QString &name) const;
    std::optional<ProColor> timerColor(const QUuid &id, const WireMessage &link) const;
    std::optional<ProColor> groupColor() const;
    std::optional<bool> holds(const ProVisibility::Condition &c, const ProSlide *in) const;
    const ProPresentation *document() const;
    const ProCue *cue() const;
    AppContext *context;
};

/// When the objects of a slide appear and disappear. Step 0 runs by itself; each later step waits for one click.
struct BuildSchedule {
    struct Event { QString element; bool isIn = true; int step = 0; double begin = 0; Transition transition; bool operator==(const Event &) const = default; };
    QList<Event> events;
    /// Clicks needed before the slide is complete.
    int clicks = 0;
    BuildSchedule() = default;
    explicit BuildSchedule(const ProSlide &s);
    bool has(const QString &element) const;
    /// Whether an element is on screen once every step up to and including `step` has finished; -1 is the moment before anything ran.
    bool isShown(const QString &element, int afterStep) const;
    bool operator==(const BuildSchedule &) const = default;
};
namespace builds {
/// Runs the next on-click build of the slide on air. False when it has none left, and the next slide is due.
bool advance(LiveState *live);
/// The same for the slide of the announcements.
bool advanceAnnouncement(LiveState *live);
/// The slide's own transition, or nothing to use the global one. A record whose effect is switched off does not count, except a cut: that one is always stored as switched off.
std::optional<Transition> ownTransition(const ProSlide &s);
}

/// What a box of a stage layout shows.
class StageValues {
public:
    struct Value {
        enum class Kind { Nothing, Text, Slide, Screen, File };
        Kind kind = Kind::Nothing;
        QString text;                     ///< words, or the path of a file
        std::optional<ProColor> color;
        ProSlide slide;
        QUuid screen;
        bool operator==(const Value &) const = default;
    };
    explicit StageValues(AppContext *c) : context(c) {}
    Value value(const StageLayoutSpec::Content &c) const;
    /// The assigned layout, else the first one, else a built-in one, so a stage screen is never blank by accident.
    static StageLayoutSpec layout(const QUuid &screen, const Workspace &ws);
    /// Ready-made layouts: for the band, for singers far from the screen, for a speaker.
    static QList<StageLayoutSpec> builtIn();
private:
    std::optional<QString> chart() const;
    AppContext *context;
};

} // namespace amvon
