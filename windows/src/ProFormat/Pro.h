#pragma once
#include "Wire.h"
#include <QColor>
#include <QRectF>
#include <QSizeF>
#include <QUrl>

// Typed, lossless views over a .pro document. Every type keeps its `raw` message; accessors patch single fields,
// so data this app does not understand survives a save. Field numbers were confirmed on real files (see SPEC.md 10a).
// Same names and behaviour as Sources/ProFormat of the Mac app.

namespace amvon {

/// A new identifier the way .pro files write them: upper case, without braces.
QString newProID();
inline bool sameID(const QString &a, const QString &b) { return a.compare(b, Qt::CaseInsensitive) == 0; }

struct ProColor {
    double r = 0, g = 0, b = 0, a = 1;
    ProColor() = default;
    constexpr ProColor(double r, double g, double b, double a = 1) : r(r), g(g), b(b), a(a) {}
    explicit ProColor(const WireMessage &m);
    explicit ProColor(const QColor &c) : r(c.redF()), g(c.greenF()), b(c.blueF()), a(c.alphaF()) {}
    static constexpr ProColor white() { return {1, 1, 1}; }
    static constexpr ProColor black() { return {0, 0, 0}; }
    WireMessage raw() const;
    QColor color() const;
    bool operator==(const ProColor &) const = default;
};
size_t qHash(const ProColor &c, size_t seed = 0) noexcept;

struct ProSize {
    double width = 1920, height = 1080;
    QSizeF size() const { return {width, height}; }
    bool operator==(const ProSize &) const = default;
};
struct ProRect {
    double x = 0, y = 0, width = 0, height = 0;
    QRectF rect() const { return {x, y, width, height}; }
    static ProRect from(const QRectF &r) { return {r.x(), r.y(), r.width(), r.height()}; }
    bool operator==(const ProRect &) const = default;
};

/// Base of every record: equal when the bytes are.
struct ProRecord {
    WireMessage raw;
    ProRecord() = default;
    explicit ProRecord(WireMessage m) : raw(std::move(m)) {}
    bool operator==(const ProRecord &) const = default;
protected:
    QString uuid(std::initializer_list<int> path, int field = 1) const;
};
WireMessage uuidMessage(const QString &id);

// MARK: Media

struct ProMedia : ProRecord {
    enum class Content { Audio, Image, Video, Unknown };
    using ProRecord::ProRecord;
    ProMedia() = default;
    ProMedia(const QUrl &url, Content content, ProSize size = {});
    QString id() const { return uuid({1}); }
    Content content() const { return raw.has(4) ? Content::Audio : raw.has(5) ? Content::Image : raw.has(6) ? Content::Video : Content::Unknown; }
    /// Files written on a Mac hold Mac paths, those written on Windows hold Windows ones. `AppContext::resolve` finds the file on this computer.
    std::optional<QUrl> url() const;
    void setUrl(const QUrl &url);
    /// Path relative to a known root, used to find files moved between computers. `root` says which place is meant.
    std::optional<QString> relativePath() const;
    int relativeRoot() const;
};

// MARK: Slide, elements

struct ProShadow {
    double angle = 315, offset = 5, blur = 5, opacity = 0.75;
    ProColor color = ProColor::black();
    static ProShadow from(const WireMessage &m);
    void write(WireMessage &m) const;
    bool operator==(const ProShadow &) const = default;
};
struct ProPathPoint {
    double x = 0, y = 0, inX = 0, inY = 0, outX = 0, outY = 0;
    bool isCurved() const { return inX != x || inY != y || outX != x || outY != y; }
    bool operator==(const ProPathPoint &) const = default;
};

struct ProElement : ProRecord {
    enum class VerticalAlignment { Top = 0, Middle = 1, Bottom = 2 };
    enum class Capitalization { None = 0, AllCaps = 1, SmallCaps = 2, Title = 3, Start = 4 };
    enum class Scaling { None = 0, Container = 1, FontDown = 2, FontUp = 3, FontBoth = 4 };
    enum class LineTransform { None = 0, SingleLine = 1, WordPerLine = 2, CharacterPerLine = 3, ReplaceReturns = 4 };
    enum class Alignment { Left = 0, Right = 1, Center = 2, Justified = 3, Natural = 4 };
    using ProRecord::ProRecord;
    ProElement() = default;
    ProElement(const QString &name, const ProRect &frame, const std::optional<QByteArray> &rtf = std::nullopt);

    QString id() const { return uuid({1, 1}); }
    void setId(const QString &v);
    QString name() const;
    void setName(const QString &v);
    ProRect frame() const;
    void setFrame(const ProRect &v);
    double rotation() const { return g().real(4).value_or(0); }
    void setRotation(double v);
    double opacity() const { return g().real(5).value_or(0); }
    void setOpacity(double v);
    QList<ProPathPoint> path() const;
    bool fillEnabled() const;
    void setFillEnabled(bool v);
    std::optional<ProColor> fillColor() const;
    void setFillColor(const std::optional<ProColor> &v);
    std::optional<ProMedia> fillMedia() const;
    void setFillMedia(const std::optional<ProMedia> &v);
    bool strokeEnabled() const;
    void setStrokeEnabled(bool v);
    double strokeWidth() const;
    void setStrokeWidth(double v);
    ProColor strokeColor() const;
    void setStrokeColor(const ProColor &v);
    bool shadowEnabled() const;
    void setShadowEnabled(bool v);
    ProShadow shadow() const;
    void setShadow(const ProShadow &v);

    // Text
    std::optional<QByteArray> rtf() const;
    void setRtf(const std::optional<QByteArray> &v);
    VerticalAlignment verticalAlignment() const;
    void setVerticalAlignment(VerticalAlignment v);
    Scaling textScaling() const;
    void setTextScaling(Scaling v);
    /// The size words must not get smaller than when the box makes them smaller. ProPresenter has no such limit, so the number is a field of our own (50001), which it skips.
    std::optional<double> smallestText() const;
    void setSmallestText(std::optional<double> v);
    LineTransform lineTransform() const;
    void setLineTransform(LineTransform v);
    bool isHidden() const { return g().boolean(16); }
    void setHidden(bool v);
    bool isLocked() const { return g().boolean(6); }
    void setLocked(bool v);
    Capitalization capitalization() const;
    void setCapitalization(Capitalization v);
    std::optional<Alignment> alignment() const;
    void setAlignment(std::optional<Alignment> v);
    std::optional<QString> fontName() const;
    void setFontName(const std::optional<QString> &v);
    std::optional<double> fontSize() const;
    void setFontSize(std::optional<double> v);
    std::optional<ProColor> textColor() const;
    void setTextColor(const std::optional<ProColor> &v);
    bool textShadowEnabled() const;
    void setTextShadowEnabled(bool v);
    ProShadow textShadow() const;
    void setTextShadow(const ProShadow &v);
    /// `Graphics.Element`, where everything but the text's links lives.
    WireMessage g() const { return raw.message(1).value_or(WireMessage()); }
};

/// A slide as stored in a presentation (`raw.1` is the canvas) or in a theme.
struct ProSlide : ProRecord {
    using ProRecord::ProRecord;
    ProSlide() = default;
    explicit ProSlide(const ProSize &size);
    static std::optional<ProSlide> parse(const QByteArray &d);
    QString id() const { return uuid({1, 7}); }
    void setId(const QString &v);
    ProSize size() const;
    void setSize(const ProSize &v);
    bool drawsBackground() const;
    void setDrawsBackground(bool v);
    ProColor background() const;
    void setBackground(const ProColor &v);
    /// Back to front.
    QList<ProElement> elements() const;
    void setElements(const QList<ProElement> &v);
    std::optional<QByteArray> notesRTF() const;
    void setNotesRTF(const std::optional<QByteArray> &v);
};

// MARK: Cue, actions

struct ProReference;
struct ProLabel;
struct ProAdvance;

struct ProAction : ProRecord {
    /// Types without a name stay readable through `typeCode` and are preserved.
    enum Kind { Stage = 1, Media = 2, Timer = 3, Communication = 4, Clear = 5, Prop = 6, Mask = 7, Message = 8, Slide = 11, Look = 18, AudioInput = 19, SlideDestination = 22, Macro = 23, ClearGroup = 24 };
    struct StageAssignment { QString screenID, screenName, layoutID, layoutName; };
    using ProRecord::ProRecord;
    ProAction() = default;
    explicit ProAction(Kind kind, const QString &name = {});
    QString id() const { return uuid({1}); }
    QString name() const { return raw.string(2).value_or(QString()); }
    void setName(const QString &v) { raw.setString(2, v); }
    bool isEnabled() const { return raw.boolean(6); }
    void setEnabled(bool v) { raw.setBool(6, v); }
    int typeCode() const { return int(raw.integer(9).value_or(0)); }
    bool is(Kind k) const { return typeCode() == k; }
    std::optional<ProSlide> slide() const;
    void setSlide(const std::optional<ProSlide> &v);
    std::optional<ProMedia> media() const;
    void setMedia(const std::optional<ProMedia> &v);
    /// Stage screen → layout assignments.
    QList<StageAssignment> stageAssignments() const;

    // Defined in Core/SlideActions.cpp.
    std::optional<ProLabel> label() const;
    void setLabel(const std::optional<ProLabel> &v);
    /// What a look, timer, prop, message, macro or clear group action points at.
    std::optional<ProReference> reference() const;
};

struct ProCue : ProRecord {
    using ProRecord::ProRecord;
    static ProCue blank(const ProSize &size = {});
    QString id() const { return uuid({1}); }
    void setId(const QString &v) { raw.setMessage(1, uuidMessage(v)); }
    QString name() const { return raw.string(2).value_or(QString()); }
    void setName(const QString &v) { raw.setString(2, v); }
    bool isEnabled() const { return raw.boolean(12); }
    void setEnabled(bool v) { raw.setBool(12, v); }
    QList<ProAction> actions() const;
    void setActions(const QList<ProAction> &v);
    std::optional<ProSlide> slide() const;
    void setSlide(const std::optional<ProSlide> &v);
    /// A slide with a passage of the Bible, pasted into another presentation. It keeps the look of verses there.
    /// ProPresenter has no such mark on a slide, so it is a field of our own (50001), which it skips.
    bool isScripture() const { return raw.integer(50001) == 1; }
    void setScripture(bool v);

    // Defined in Core/SlideActions.cpp.
    std::optional<ProLabel> label() const;
    void setLabel(const std::optional<ProLabel> &v);
    /// Letter or digit that shows this slide, see `ProKey`.
    std::optional<int> hotKey() const;
    void setHotKey(std::optional<int> v);
    std::optional<ProAdvance> advance() const;
    void setAdvance(const std::optional<ProAdvance> &v);
};

// MARK: Presentation

struct ProGroup : ProRecord {
    using ProRecord::ProRecord;
    ProGroup() = default;
    ProGroup(const QString &name, const ProColor &color);
    QString id() const { return uuid({1, 1}); }
    void setId(const QString &v);
    QString name() const;
    void setName(const QString &v);
    std::optional<ProColor> color() const;
    void setColor(const std::optional<ProColor> &v);
    /// Letter index of the hot key: 1 = A.
    std::optional<int> hotKey() const;
    void setHotKey(std::optional<int> v);
    QStringList cueIDs() const;
    void setCueIDs(const QStringList &v);
};
struct ProArrangement : ProRecord {
    using ProRecord::ProRecord;
    ProArrangement() = default;
    ProArrangement(const QString &name, const QStringList &groupIDs);
    QString id() const { return uuid({1}); }
    QString name() const { return raw.string(2).value_or(QString()); }
    void setName(const QString &v) { raw.setString(2, v); }
    QStringList groupIDs() const;
    void setGroupIDs(const QStringList &v);
};

class ProPresentation {
public:
    /// Everything except groups, cues and arrangements, which live in the lists below.
    WireMessage raw;
    QList<ProGroup> groups;
    QList<ProCue> cues;
    QList<ProArrangement> arrangements;

    ProPresentation() = default;
    explicit ProPresentation(const QString &name, const ProSize &size = {});
    static std::optional<ProPresentation> parse(const QByteArray &data, QString *error = nullptr);
    QByteArray encoded() const;
    bool operator==(const ProPresentation &o) const;

    QString id() const;
    void setId(const QString &v) { raw.setMessage(2, uuidMessage(v)); }
    QString name() const { return raw.string(3).value_or(QString()); }
    void setName(const QString &v) { raw.setString(3, v); }
    std::optional<QString> selectedArrangementID() const;
    void setSelectedArrangementID(const std::optional<QString> &v);
    const ProCue *cue(const QString &id) const;
    ProCue *cue(const QString &id);

    struct Step { ProGroup group; ProCue cue; };
    /// Slides in running order: the arrangement if one is given, otherwise group order. File order of cues is meaningless.
    /// An empty string means group order even when the file selects an arrangement.
    QList<Step> sequence(const std::optional<QString> &arrangement = std::nullopt) const;

    /// True when the slides of this presentation go to the announcements layer: over the main slides, and without replacing them.
    /// Kept in the file, where ProPresenter keeps it too.
    bool isAnnouncement() const { return raw.integer(19) == 1; }
    void setAnnouncement(bool v);
    /// The same answer straight from a file, without reading its slides.
    static bool isAnnouncement(const QByteArray &file);
    /// True for passages of the Bible: the file names the book they are from. The style of a screen makes their words fit, however long they are.
    bool isScripture() const { return raw.message(15).has_value(); }
    /// The same for one slide: verses may also stand among the words of a song.
    bool isScripture(const ProCue &c) const { return isScripture() || c.isScripture(); }
};

// MARK: Theme file

struct ProTheme {
    struct Slide : ProRecord {
        using ProRecord::ProRecord;
        QString name() const { return raw.string(2).value_or(QString()); }
        void setName(const QString &v) { raw.setString(2, v); }
        ProSlide slide() const { return ProSlide(raw); }
        void setSlide(const ProSlide &v) { raw.setMessage(1, v.raw.message(1)); }
        QString id() const { return slide().id(); }
    };
    WireMessage raw;
    QList<Slide> slides;
    static std::optional<ProTheme> parse(const QByteArray &data, QString *error = nullptr);
    QByteArray encoded() const;
    bool operator==(const ProTheme &) const = default;
};

} // namespace amvon
