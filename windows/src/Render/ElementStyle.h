#pragma once
#include "Core/Models.h"
#include <variant>

// Everything a slide object can carry beyond ProFormat's basics. Each setter patches single fields and keeps what it does not know.
// The same as Sources/Render/ElementStyle.swift; there they are properties, here functions that take the object first: `margins(e)`, `setMargins(e, m)`.

namespace amvon {

struct ProInsets {
    double left = 0, right = 0, top = 0, bottom = 0;
    bool operator==(const ProInsets &) const = default;
};
struct ProGradient {
    enum class Kind { Linear = 0, Radial = 1, Angle = 2 };
    struct Stop { ProColor color; double position = 0, blend = 0.5; bool operator==(const Stop &) const = default; };
    Kind kind = Kind::Linear;
    double angle = 270, length = 1;
    QList<Stop> stops{{ProColor(0.16, 0.45, 0.62), 0}, {ProColor(0.05, 0.12, 0.22), 1}};
    static ProGradient from(const WireMessage &raw);
    WireMessage raw(const std::optional<WireMessage> &over) const;
    bool operator==(const ProGradient &) const = default;
};
struct ProShape {
    enum class Kind { Rectangle = 1, Ellipse, Triangle, RightTriangle, Rhombus, Star, Polygon, Custom, Arrow, DoubleArrow, Rounded };
    Kind kind = Kind::Rectangle;
    int points = 5;          ///< star: points, polygon: sides
    double inner = 0.4;      ///< star
    /// Corner of the arrow head: how far along it starts, and how far down the shaft begins, both 0…1.
    double x = 0.6, y = 0.25;
    double radius = 0.2;     ///< rounded: a part of the shorter side, 0…0.5
    static ProShape from(const std::optional<WireMessage> &raw);
    void write(WireMessage &m) const;
    /// Outline in unit space for a box of this size; nothing for a custom path, which only exists as points.
    std::optional<QList<ProPathPoint>> outline(double width, double height) const;
    bool operator==(const ProShape &) const;
};
struct ProFeather {
    enum class Style { Inside = 0, Center = 1, Outside = 2 };
    bool isEnabled = false;
    Style style = Style::Inside;
    double radius = 0.05;    ///< a part of half the shorter side, 0…1
    bool operator==(const ProFeather &) const = default;
};
/// Shows the fill only behind the lines of text.
struct ProLineBackground {
    enum class Style { FullWidth = 0, LineWidth = 1, LongestLine = 2 };
    bool isEnabled = false;
    Style style = Style::FullWidth;
    double addedWidth = 0, addedHeight = 0, shiftX = 0, shiftY = 0;
    bool operator==(const ProLineBackground &) const = default;
};
struct ProScroller {
    enum class Direction { Left = 0, Right = 1, Up = 2, Down = 3 };
    /// `gap` is a part of the slide's width (or height) left empty between repeats; fades are parts of the box.
    bool isEnabled = false;
    double rate = 0.5;
    bool repeats = true;
    double gap = 100.0 / 1920;
    Direction direction = Direction::Left;
    bool startsOffScreen = false;
    double fadeStart = 0, fadeEnd = 0;
    bool operator==(const ProScroller &) const = default;
};
struct ProBuild {
    enum class Start { OnClick = 0, WithPrevious = 1, AfterPrevious = 2, WithSlide = 3 };
    QString id = newProID();
    Start start = Start::OnClick;
    double delay = 0;
    Transition transition{Transition::Kind::Dissolve, 0.6};
    static ProBuild from(const WireMessage &m);
    WireMessage raw(const std::optional<WireMessage> &over, const QString &element) const;
    bool operator==(const ProBuild &) const = default;
};
struct ProGuide {
    QString id = newProID();
    bool isVertical = false;
    double position = 0;
    bool operator==(const ProGuide &) const = default;
};
/// When an object is shown while on air.
struct ProVisibility {
    enum class Mode { All = 0, Any = 1, None = 2 };
    enum class Playing { HasTimeLeft = 0, HasEnded = 1, IsRunning = 2, IsStopped = 3, IsLooping = 4, IsNotLooping = 5 };
    struct Condition {
        enum class Kind { Element, Timer, Video, Audio, Recording, VideoInput, Other };
        Kind kind = Kind::Element;
        QString id, name;                         ///< element, timer
        bool on = true;                           ///< element: has text; recording: runs; video input: is on
        Playing playing = Playing::HasTimeLeft;   ///< timer, video, audio
        int index = 0;                            ///< video input
        QByteArray other;                         ///< a condition written by a newer program; kept as it is
        bool operator==(const Condition &) const = default;
    };
    Mode mode = Mode::All;
    QList<Condition> conditions;
    static ProVisibility from(const WireMessage &m);
    WireMessage raw() const;
    bool operator==(const ProVisibility &) const = default;
};

// MARK: Transitions
/// Reads a stored transition. Movements this app does not have become a dissolve of the same length.
Transition transitionFrom(const WireMessage &m);
/// Keeps the stored effect when only the length changed, so unfamiliar effects and their settings survive.
WireMessage transitionRaw(const Transition &t, const std::optional<WireMessage> &over = std::nullopt);

// MARK: Object
/// Every object carries a text blob, shapes too. This tells words that a theme restyles from plain shapes.
bool isTextBox(const ProElement &e);
bool flippedHorizontally(const ProElement &e);
bool flippedVertically(const ProElement &e);
void setFlipped(ProElement &e, bool horizontally, bool vertically);
bool isAspectLocked(const ProElement &e);
void setAspectLocked(ProElement &e, bool v);
ProShape shape(const ProElement &e);
bool isPathClosed(const ProElement &e);
/// Sets a ready-made shape and the outline that goes with it.
void setShape(ProElement &e, const ProShape &s);
void setPath(ProElement &e, const QList<ProPathPoint> &points, bool closed, const ProShape &s = {ProShape::Kind::Custom});
/// Moves or resizes the object. Rounded corners keep their look, so their outline is worked out again.
void place(ProElement &e, const ProRect &f);
std::optional<ProGradient> fillGradient(const ProElement &e);
void setFillGradient(ProElement &e, const std::optional<ProGradient> &g);
/// A fill has exactly one kind; these remove the others, unlike the plain setters.
void fillWith(ProElement &e, const ProColor &c);
void fillWith(ProElement &e, const ProMedia &m);
int strokeStyle(const ProElement &e);
void setStrokeStyle(ProElement &e, int v);
/// Dash lengths for drawing, in slide units.
QList<double> strokeDashes(const ProElement &e);
ProFeather feather(const ProElement &e);
void setFeather(ProElement &e, const ProFeather &v);
ProLineBackground lineBackground(const ProElement &e);
void setLineBackground(ProElement &e, const ProLineBackground &v);
ProInsets margins(const ProElement &e);
void setMargins(ProElement &e, const ProInsets &v);
/// What replaces line breaks when `lineTransform` is `ReplaceReturns`.
QString lineDelimiter(const ProElement &e);
void setLineDelimiter(ProElement &e, const QString &v);
ProScroller scroller(const ProElement &e);
void setScroller(ProElement &e, const ProScroller &v);
std::optional<ProBuild> buildIn(const ProElement &e);
void setBuildIn(ProElement &e, const std::optional<ProBuild> &v);
std::optional<ProBuild> buildOut(const ProElement &e);
void setBuildOut(ProElement &e, const std::optional<ProBuild> &v);
/// The live source of the text, if any: a message with a single field whose number tells the kind (see `LiveValues::string`).
std::optional<WireMessage> textLink(const ProElement &e);
void setTextLink(ProElement &e, const std::optional<WireMessage> &v);
/// The name of the timer the text counts along with, if it does.
std::optional<QString> linkedTimer(const ProElement &e);
std::optional<ProVisibility> visibility(const ProElement &e);
void setVisibility(ProElement &e, const std::optional<ProVisibility> &v);

// MARK: Slide
/// Identifiers of builds, in the order they run.
QStringList buildOrder(const ProSlide &s);
void setBuildOrder(ProSlide &s, const QStringList &v);
QList<ProGuide> guides(const ProSlide &s);
void setGuides(ProSlide &s, const QList<ProGuide> &v);
/// This slide's own transition; nothing uses the presentation's. Slides of presentations only.
std::optional<Transition> transition(const ProSlide &s);
void setTransition(ProSlide &s, const std::optional<Transition> &v);
std::optional<Transition> transition(const ProPresentation &p);
void setTransition(ProPresentation &p, const std::optional<Transition> &v);
/// Boxes whose words can be typed over in place, from top to bottom. Words that come from elsewhere, such as a clock, are left out.
QList<ProElement> wordBoxes(const ProSlide &s);

// MARK: Pictures
enum class PictureScaling { Fit = 0, Fill = 1, Stretch = 2, Custom = 3 };
PictureScaling scaling(const ProMedia &m);
void setScaling(ProMedia &m, PictureScaling v);
/// 0 centre, then clockwise from the top left corner.
int alignment(const ProMedia &m);
void setAlignment(ProMedia &m, int v);
bool flippedHorizontally(const ProMedia &m);
bool flippedVertically(const ProMedia &m);
void setFlipped(ProMedia &m, bool horizontally, bool vertically);
/// Fills the empty edges of a fitted picture with a blurred copy of it.
bool blursEdges(const ProMedia &m);
void setBlursEdges(ProMedia &m, bool v);
int turns(const ProMedia &m);
void setTurns(ProMedia &m, int v);
/// Parts of the picture cut off at each side, 0…1; nothing when cropping is off.
std::optional<ProInsets> crop(const ProMedia &m);
void setCrop(ProMedia &m, const std::optional<ProInsets> &v);

/// Protobuf leaves zero values out; so do we.
void setNonZero(WireMessage &m, int n, double v);
void setNonZeroInt(WireMessage &m, int n, qint64 v);

} // namespace amvon
