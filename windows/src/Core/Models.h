#pragma once
#include "Json.h"
#include "KeyShortcut.h"
#include <QHash>

// The user's lists: everything kept in Settings/*.json. Same fields and files as Sources/Core/Models.swift of the Mac app.

namespace amvon {

/// Output layers, top to bottom. Timers took the place messages had, so files call that layer "messages".
enum class OutputLayer { Mask, Timers, Props, Announcements, Slide, Media, VideoInput, Audio };
inline constexpr OutputLayer allLayers[] = {OutputLayer::Mask, OutputLayer::Timers, OutputLayer::Props, OutputLayer::Announcements, OutputLayer::Slide, OutputLayer::Media, OutputLayer::VideoInput, OutputLayer::Audio};
/// What people read: "Video input".
QString title(OutputLayer l);

/// Some of the output layers.
struct LayerSet {
    quint32 bits = 0;
    LayerSet() = default;
    LayerSet(std::initializer_list<OutputLayer> l) { for (auto x : l) insert(x); }
    static LayerSet all() { LayerSet s; for (auto l : allLayers) s.insert(l); return s; }
    bool contains(OutputLayer l) const { return bits & (1u << int(l)); }
    void insert(OutputLayer l) { bits |= 1u << int(l); }
    void remove(OutputLayer l) { bits &= ~(1u << int(l)); }
    LayerSet without(OutputLayer l) const { LayerSet s = *this; s.remove(l); return s; }
    bool isEmpty() const { return bits == 0; }
    QList<OutputLayer> list() const { QList<OutputLayer> r; for (auto l : allLayers) if (contains(l)) r.append(l); return r; }
    QJsonValue toJson() const;
    bool fromJson(const QJsonValue &j);
    bool operator==(const LayerSet &) const = default;
};

enum class MediaScaling { Fit, Fill, Stretch, FitWithBlur };
enum class PlaybackMode { Stop, Loop, Next };

struct Transition {
    enum class Kind { Cut, Dissolve, FadeThroughBlack, SlideLeft, SlideRight, SlideUp, SlideDown, Zoom, Wipe };
    Kind kind = Kind::Dissolve;
    double duration = 0.3;
    template<class V, class S> static void fields(V &v, S &s) { v("kind", s.kind); v("duration", s.duration); }
    bool operator==(const Transition &) const = default;
};
/// What people read: "Fade through black".
QString title(Transition::Kind k);

/// A folder with songs.
struct Library {
    QString name;
    QString path;
    bool isExternal = false;
    bool operator==(const Library &) const = default;
};

struct PlaylistItem {
    struct Content {
        enum class Kind { Header, Presentation, Media, Placeholder };
        Kind kind = Kind::Placeholder;
        ProColor color;                     ///< header
        QString path;                       ///< presentation, media
        std::optional<QString> arrangement; ///< presentation
        static Content header(const ProColor &c) { return {Kind::Header, c, {}, {}}; }
        static Content presentation(const QString &path, const std::optional<QString> &arrangement = {}) { return {Kind::Presentation, {}, path, arrangement}; }
        static Content media(const QString &path) { return {Kind::Media, {}, path, {}}; }
        QJsonValue toJson() const;
        bool fromJson(const QJsonValue &j);
        bool operator==(const Content &) const = default;
    };
    QUuid id = QUuid::createUuid();
    QString name;
    Content content;
    template<class V, class S> static void fields(V &v, S &s) { v("id", s.id); v("name", s.name); v("content", s.content); }
    bool operator==(const PlaylistItem &) const = default;
};
struct Playlist {
    QUuid id = QUuid::createUuid();
    QString name;
    QList<PlaylistItem> items;
    std::optional<QString> folder;
    template<class V, class S> static void fields(V &v, S &s) { v("id", s.id); v("name", s.name); v("items", s.items); v("folder", s.folder); }
    bool operator==(const Playlist &) const = default;
};

struct Command;

/// Colour and focus adjustments. The defaults leave the picture untouched.
struct MediaEffects {
    /// brightness −1…1, contrast and saturation 0…2 (1 = unchanged), hue in degrees, everything else 0…1.
    double brightness = 0, contrast = 1, saturation = 1, hue = 0, blur = 0, tintAmount = 0, monochrome = 0, sepia = 0, vignette = 0;
    ProColor tint{0.13, 0.45, 0.75};
    bool isNeutral() const { MediaEffects n; n.tint = tint; return *this == n; }
    template<class V, class S> static void fields(V &v, S &s)
    {
        v("brightness", s.brightness); v("contrast", s.contrast); v("saturation", s.saturation); v("hue", s.hue); v("blur", s.blur);
        v("tintAmount", s.tintAmount); v("monochrome", s.monochrome); v("sepia", s.sepia); v("vignette", s.vignette); v("tint", s.tint);
    }
    bool operator==(const MediaEffects &) const = default;
};
/// A named point in a file. Playing past it runs the command.
struct MediaMarker {
    QUuid id = QUuid::createUuid();
    double time = 0;
    QString name;
    Boxed<Command> command;
    template<class V, class S> static void fields(V &v, S &s) { v("id", s.id); v("time", s.time); v("name", s.name); v("command", s.command); }
    bool operator==(const MediaMarker &) const = default;
};
/// What a media item can do beyond the basic fields of `MediaItem`.
struct MediaOptions {
    bool flipHorizontal = false, flipVertical = false;
    MediaEffects effects;
    /// Seconds by which the end of a loop dissolves into its start; 0 loops without overlap.
    double softLoop = 0;
    /// Plays a loop this many times, then stops. Nothing loops until cleared.
    std::optional<int> loopCount;
    /// Leaves the layer when playback stops instead of holding the last picture.
    bool clearsAtEnd = false;
    /// Nothing uses the general transition.
    std::optional<double> fadeIn, fadeOut;
    /// How long a picture stays before the next one when its playback mode is `next`.
    std::optional<double> stillDuration;
    /// Named markers. `MediaItem::markers` holds the same times for modules that only draw them.
    QList<MediaMarker> markers;
    /// For inputs: the identifier of the audio device that belongs to the camera.
    std::optional<QString> audioDevice;
    template<class V, class S> static void fields(V &v, S &s)
    {
        v("flipHorizontal", s.flipHorizontal); v("flipVertical", s.flipVertical); v("effects", s.effects); v("softLoop", s.softLoop); v("loopCount", s.loopCount);
        v("clearsAtEnd", s.clearsAtEnd); v("fadeIn", s.fadeIn); v("fadeOut", s.fadeOut); v("stillDuration", s.stillDuration); v("markers", s.markers); v("audioDevice", s.audioDevice);
    }
    bool operator==(const MediaOptions &) const = default;
};
struct MediaItem {
    enum class Kind { Image, Video, Audio, Input };
    QUuid id = QUuid::createUuid();
    QString name, path;
    Kind kind = Kind::Image;
    MediaScaling scaling = MediaScaling::Fill;
    PlaybackMode playback = PlaybackMode::Loop;
    double inPoint = 0;
    std::optional<double> outPoint;
    double volume = 1;
    bool isForeground = false;
    QList<double> markers;
    std::optional<MediaOptions> options;
    MediaItem() = default;
    MediaItem(const QString &name, const QString &path, Kind kind) : name(name), path(path), kind(kind) {}
    /// Reads as defaults when nothing was changed, and stores nothing in that case.
    MediaOptions settings() const;
    void setSettings(const MediaOptions &o);
    template<class F> void editSettings(F change) { auto o = settings(); change(o); setSettings(o); }
    template<class V, class S> static void fields(V &v, S &s)
    {
        v("id", s.id); v("name", s.name); v("path", s.path); v("kind", s.kind); v("scaling", s.scaling); v("playback", s.playback); v("inPoint", s.inPoint);
        v("outPoint", s.outPoint); v("volume", s.volume); v("isForeground", s.isForeground); v("markers", s.markers); v("options", s.options);
    }
    bool operator==(const MediaItem &) const = default;
};

/// How a DJ playlist plays: one set of rules for all its tracks.
struct DJRules {
    /// When a track ends: the next one follows, what played before goes on, or it is quiet.
    enum class Ending { Next, Back, Stop };
    /// The shortcut pressed while the playlist plays: put an end to it, or play another track.
    enum class Again { End, Another };
    Ending ending = Ending::Next;
    Again again = Again::End;
    /// Seconds: when this playlist takes over or gives way, and from one of its tracks into the next.
    double fade = 1, crossfade = 2;
    double volume = 1;
    /// Plays no more than this many seconds of each track.
    std::optional<double> longest;
    /// Goes on from where the playlist was left, not with a new track.
    bool resumes = false;
    std::optional<KeyShortcut> shortcut;
    template<class V, class S> static void fields(V &v, S &s)
    {
        v("ending", s.ending); v("again", s.again); v("fade", s.fade); v("crossfade", s.crossfade); v("volume", s.volume); v("longest", s.longest); v("resumes", s.resumes); v("shortcut", s.shortcut);
    }
    bool operator==(const DJRules &) const = default;
};
struct MediaPlaylist {
    QUuid id = QUuid::createUuid();
    QString name;
    QList<MediaItem> items;
    bool isAudio = false;
    std::optional<QString> folder;
    std::optional<bool> shuffles, repeats;
    /// Set for playlists of the DJ panel. They are not listed among the audio playlists.
    std::optional<DJRules> dj;
    /// Cameras and capture devices live in this playlist as items of kind `Input`: `path` is the device identifier, and the item's `id` is what `Command::videoInput` and `LiveState::videoInput` refer to.
    static QUuid inputsID() { return QUuid("A3100000-0000-4000-8000-000000000001"); }
    template<class V, class S> static void fields(V &v, S &s)
    {
        v("id", s.id); v("name", s.name); v("items", s.items); v("isAudio", s.isAudio); v("folder", s.folder); v("shuffles", s.shuffles); v("repeats", s.repeats); v("dj", s.dj);
    }
    bool operator==(const MediaPlaylist &) const = default;
};

struct TimerSpec {
    struct Kind {
        enum class Type { Countdown, Until, Elapsed };
        Type type = Type::Countdown;
        double seconds = 300;            ///< countdown: how long; until: seconds from midnight; elapsed: from
        std::optional<double> to;        ///< elapsed only
        static Kind countdown(double seconds) { return {Type::Countdown, seconds, {}}; }
        static Kind until(double secondsFromMidnight) { return {Type::Until, secondsFromMidnight, {}}; }
        static Kind elapsed(double from, std::optional<double> to = {}) { return {Type::Elapsed, from, to}; }
        /// The settings of a timer as `.pro` files and ProPresenter's own list store them.
        static std::optional<Kind> fromPro(const std::optional<WireMessage> &configuration);
        void writePro(WireMessage &configuration) const;
        QJsonValue toJson() const;
        bool fromJson(const QJsonValue &j);
        bool operator==(const Kind &) const = default;
    };
    QUuid id = QUuid::createUuid();
    QString name;
    Kind kind;
    bool allowsOverrun = false;
    template<class V, class S> static void fields(V &v, S &s) { v("id", s.id); v("name", s.name); v("kind", s.kind); v("allowsOverrun", s.allowsOverrun); }
    bool operator==(const TimerSpec &) const = default;
};
struct PropSpec {
    QUuid id = QUuid::createUuid();
    QString name;
    /// An encoded ProSlide, so props use the same editor and renderer as slides.
    QByteArray slide;
    QString collection = QStringLiteral("Default");
    Transition transition;
    std::optional<double> autoClearAfter;
    template<class V, class S> static void fields(V &v, S &s) { v("id", s.id); v("name", s.name); v("slide", s.slide); v("collection", s.collection); v("transition", s.transition); v("autoClearAfter", s.autoClearAfter); }
    bool operator==(const PropSpec &) const = default;
};

/// Everything a slide, macro, calendar entry, timeline cue, MIDI note or network call can do. Make one with the functions below.
/// JSON is the same as the Mac app's: {"clear": {"_0": "slide"}}, {"nextSlide": {}}. QML passes commands in this form too.
struct Command {
    enum class Kind { Clear, ClearAll, ClearGroup, Look, StageLayout, Macro, Timer, ShowTimer, AdjustTimer, Prop, Media, Audio, VideoInput, Slide, NextSlide, PreviousSlide, Timeline, Record, Midi, Playlist,
                      /// No longer offered and do nothing. Lists saved earlier may still hold them, and must stay readable.
                      Message, HideMessage, StageMessage };
    enum class TimerCommand { Start, Stop, Reset };
    /// A playlist of the DJ panel: `Press` does what its shortcut does, `Play` always starts a track.
    enum class PlaylistCommand { Press, Play };
    Kind kind = Kind::NextSlide;
    QUuid id, layout;               ///< what it is about; `layout` with StageLayout, where `id` is the screen
    QString text, name;             ///< macro: id, name · slide: file, cue · timeline: file · stage message: words
    OutputLayer layer = OutputLayer::Slide;
    TimerCommand timerCommand = TimerCommand::Start;
    PlaylistCommand playlistCommand = PlaylistCommand::Press;
    bool on = true;                 ///< show timer, prop, timeline, record
    double by = 0;                  ///< adjust timer
    Boxed<MediaItem> item;          ///< media, audio
    QList<int> bytes;               ///< midi
    QJsonObject tokens;             ///< message

    static Command clear(OutputLayer l);
    static Command clearAll();
    static Command clearGroup(const QUuid &id);
    static Command look(const QUuid &id);
    static Command stageLayout(const QUuid &screen, const QUuid &layout);
    static Command macro(const QString &id, const QString &name);
    static Command timer(const QUuid &id, TimerCommand c);
    static Command showTimer(const QUuid &id, bool on);
    static Command adjustTimer(const QUuid &id, double by);
    static Command prop(const QUuid &id, bool on);
    static Command media(const MediaItem &m);
    static Command audio(const MediaItem &m);
    static Command videoInput(const QUuid &id);
    static Command slide(const QString &file, const QString &cue);
    static Command nextSlide();
    static Command previousSlide();
    static Command timeline(const QString &file, bool play);
    static Command record(bool on);
    static Command midi(const QList<int> &bytes);
    static Command playlist(const QUuid &id, PlaylistCommand c);

    QJsonValue toJson() const;
    bool fromJson(const QJsonValue &j);
    static std::optional<Command> from(const QJsonValue &j) { Command c; return c.fromJson(j) ? std::optional(c) : std::nullopt; }
    bool operator==(const Command &) const = default;
};

struct MacroSpec {
    /// Text identifier, because .pro files refer to macros by theirs.
    QString id = newProID(), name;
    ProColor color{0.4, 0.4, 0.45};
    QString symbol = QStringLiteral("square.stack.3d.up"), collection = QStringLiteral("Default");
    QList<Command> commands;
    template<class V, class S> static void fields(V &v, S &s) { v("id", s.id); v("name", s.name); v("color", s.color); v("symbol", s.symbol); v("collection", s.collection); v("commands", s.commands); }
    bool operator==(const MacroSpec &) const = default;
};
struct ClearGroupSpec {
    QUuid id = QUuid::createUuid();
    QString name, symbol = QStringLiteral("xmark.circle.fill");
    LayerSet layers;
    bool stopsTimelines = true;
    template<class V, class S> static void fields(V &v, S &s) { v("id", s.id); v("name", s.name); v("symbol", s.symbol); v("layers", s.layers); v("stopsTimelines", s.stopsTimelines); }
    bool operator==(const ClearGroupSpec &) const = default;
};
struct ThemeReference {
    QString theme, slideID;
    template<class V, class S> static void fields(V &v, S &s) { v("theme", s.theme); v("slideID", s.slideID); }
    bool operator==(const ThemeReference &) const = default;
};

/// How an output that is sent as an NDI signal looks to its receivers. Its size is that of the screen.
struct NDISignal {
    /// See-through parts travel with the picture. Straight keeps colours at full strength, premultiplied has them darkened already.
    enum class Alpha { None, Straight, Premultiplied };
    /// Frames per second as a fraction, because television counts 60000 in 1001 seconds.
    int rateN = 60, rateD = 1;
    Alpha alpha = Alpha::None;
    bool sendsSound = false;
    /// Receivers in other groups do not see it. Empty: everyone does.
    QString groups;
    double rate() const { return double(qMax(1, rateN)) / qMax(1, rateD); }
    template<class V, class S> static void fields(V &v, S &s) { v("rateN", s.rateN); v("rateD", s.rateD); v("alpha", s.alpha); v("sendsSound", s.sendsSound); v("groups", s.groups); }
    bool operator==(const NDISignal &) const = default;
};
struct OutputTarget {
    struct Kind {
        enum class Type { None, Display, Window, NDI, Syphon };
        Type type = Type::None;
        quint32 display = 0;
        QString name;
        QJsonValue toJson() const;
        bool fromJson(const QJsonValue &j);
        bool operator==(const Kind &) const = default;
    };
    Kind kind;
    ProRect frame{0, 0, 1, 1};
    int delayFrames = 0;
    /// Corner offsets in unit space: top-left, top-right, bottom-right, bottom-left.
    QList<ProSize> corners{ProSize{0, 0}, ProSize{0, 0}, ProSize{0, 0}, ProSize{0, 0}};
    bool cornersEnabled = false;
    double red = 0, green = 0, blue = 0, gamma = 0, black = 0;
    bool alphaKey = false;
    /// Finds the display again after it was unplugged; without it the name is used.
    std::optional<QString> displayUUID;
    /// Used when `kind` is NDI. Nothing: the usual settings.
    std::optional<NDISignal> ndi;
    template<class V, class S> static void fields(V &v, S &s)
    {
        v("kind", s.kind); v("frame", s.frame); v("delayFrames", s.delayFrames); v("corners", s.corners); v("cornersEnabled", s.cornersEnabled); v("red", s.red); v("green", s.green); v("blue", s.blue);
        v("gamma", s.gamma); v("black", s.black); v("alphaKey", s.alphaKey); v("displayUUID", s.displayUUID); v("ndi", s.ndi);
    }
    bool operator==(const OutputTarget &) const = default;
};
struct ScreenSpec {
    struct Arrangement {
        enum class Type { Single, Mirror, Grid, EdgeBlend };
        Type type = Type::Single;
        int rows = 1, columns = 1;
        double overlap = 0;
        QJsonValue toJson() const;
        bool fromJson(const QJsonValue &j);
        bool operator==(const Arrangement &) const = default;
    };
    QUuid id = QUuid::createUuid();
    QString name;
    bool isStage = false;
    ProSize size;
    Arrangement arrangement;
    QList<OutputTarget> outputs{OutputTarget()};
    ProColor background = ProColor::black();
    std::optional<QUuid> stageLayout;
    template<class V, class S> static void fields(V &v, S &s)
    {
        v("id", s.id); v("name", s.name); v("isStage", s.isStage); v("size", s.size); v("arrangement", s.arrangement); v("outputs", s.outputs); v("background", s.background); v("stageLayout", s.stageLayout);
    }
    bool operator==(const ScreenSpec &) const = default;
};
struct LookSpec {
    struct Screen {
        LayerSet layers = LayerSet::all().without(OutputLayer::Mask);
        std::optional<ThemeReference> theme;
        std::optional<QUuid> mask;
        template<class V, class S> static void fields(V &v, S &s) { v("layers", s.layers); v("theme", s.theme); v("mask", s.mask); }
        bool operator==(const Screen &) const = default;
    };
    QUuid id = QUuid::createUuid();
    QString name;
    QHash<QUuid, Screen> screens;
    Transition transition{Transition::Kind::Dissolve, 1};
    Screen screen(const QUuid &id) const { return screens.value(id); }
    template<class V, class S> static void fields(V &v, S &s) { v("id", s.id); v("name", s.name); v("screens", s.screens); v("transition", s.transition); }
    bool operator==(const LookSpec &) const = default;
};
struct MaskSpec {
    QUuid id = QUuid::createUuid();
    QString name;
    QByteArray slide;
    template<class V, class S> static void fields(V &v, S &s) { v("id", s.id); v("name", s.name); v("slide", s.slide); }
    bool operator==(const MaskSpec &) const = default;
};
struct StageLayoutSpec {
    struct Content {
        enum class Type { Text, CurrentSlideText, NextSlideText, CurrentSlideImage, NextSlideImage, CurrentNotes, NextNotes, Clock, Timer, VideoCountdown, AudioCountdown, StageMessage, ScreenPreview, GroupName, SlideCount, PresentationName, ChordChart, Timecode, CaptureStatus };
        Type type = Type::CurrentSlideText;
        QString text;   ///< Text
        QUuid id;       ///< Timer, ScreenPreview
        QJsonValue toJson() const;
        bool fromJson(const QJsonValue &j);
        bool operator==(const Content &) const = default;
    };
    struct Box {
        QUuid id = QUuid::createUuid();
        Content content;
        ProRect frame;
        QString font = QStringLiteral("Helvetica Neue");
        double size = 80;
        ProColor color = ProColor::white();
        int alignment = int(ProElement::Alignment::Center);
        bool fitsText = true;
        /// With `fitsText`: `size` is the biggest the words get. `growsText`: they may get bigger too. `smallest`: but never smaller than this.
        std::optional<bool> growsText;
        std::optional<double> smallest;
        template<class V, class S> static void fields(V &v, S &s)
        {
            v("id", s.id); v("content", s.content); v("frame", s.frame); v("font", s.font); v("size", s.size); v("color", s.color); v("alignment", s.alignment); v("fitsText", s.fitsText); v("growsText", s.growsText); v("smallest", s.smallest);
        }
        bool operator==(const Box &) const = default;
    };
    QUuid id = QUuid::createUuid();
    QString name;
    ProSize size;
    ProColor background = ProColor::black();
    QList<Box> boxes;
    template<class V, class S> static void fields(V &v, S &s) { v("id", s.id); v("name", s.name); v("size", s.size); v("background", s.background); v("boxes", s.boxes); }
    bool operator==(const StageLayoutSpec &) const = default;
};
struct NamedColor {
    QString name;
    ProColor color;
    std::optional<QString> key;
    template<class V, class S> static void fields(V &v, S &s) { v("name", s.name); v("color", s.color); v("key", s.key); }
    bool operator==(const NamedColor &) const = default;
};
struct MediaRules {
    /// Off: everything points to files where they are. On: added files are copied into the workspace and used from there.
    bool copiesFiles = false;
    template<class V, class S> static void fields(V &v, S &s) { v("copiesFiles", s.copiesFiles); }
    bool operator==(const MediaRules &) const = default;
};

} // namespace amvon

namespace amvon::json {
/// Swift writes dictionaries with such keys as a flat list: key, value, key, value.
template<class T> struct Codec<QHash<QUuid, T>> {
    static QJsonValue write(const QHash<QUuid, T> &v)
    {
        auto keys = v.keys();
        std::sort(keys.begin(), keys.end());
        QJsonArray a;
        for (const auto &k : keys) { a.append(text(k)); a.append(json::write(v[k])); }
        return a;
    }
    static bool read(const QJsonValue &j, QHash<QUuid, T> &v)
    {
        const auto a = j.toArray();
        v.clear();
        for (qsizetype i = 0; i + 1 < a.size(); i += 2) {
            QUuid k; T t{};
            if (!json::read(QJsonValue(a[i]), k) || !json::read(QJsonValue(a[i + 1]), t)) return false;
            v.insert(k, t);
        }
        return j.isArray();
    }
};
}

AMVON_NAMES(amvon::OutputLayer, {OutputLayer::Mask, "mask"}, {OutputLayer::Timers, "messages"}, {OutputLayer::Props, "props"}, {OutputLayer::Announcements, "announcements"}, {OutputLayer::Slide, "slide"}, {OutputLayer::Media, "media"}, {OutputLayer::VideoInput, "videoInput"}, {OutputLayer::Audio, "audio"})
AMVON_NAMES(amvon::MediaScaling, {MediaScaling::Fill, "fill"}, {MediaScaling::Fit, "fit"}, {MediaScaling::Stretch, "stretch"}, {MediaScaling::FitWithBlur, "fitWithBlur"})
AMVON_NAMES(amvon::PlaybackMode, {PlaybackMode::Stop, "stop"}, {PlaybackMode::Loop, "loop"}, {PlaybackMode::Next, "next"})
AMVON_NAMES(amvon::Transition::Kind, {Transition::Kind::Cut, "cut"}, {Transition::Kind::Dissolve, "dissolve"}, {Transition::Kind::FadeThroughBlack, "fadeThroughBlack"}, {Transition::Kind::SlideLeft, "slideLeft"}, {Transition::Kind::SlideRight, "slideRight"}, {Transition::Kind::SlideUp, "slideUp"}, {Transition::Kind::SlideDown, "slideDown"}, {Transition::Kind::Zoom, "zoom"}, {Transition::Kind::Wipe, "wipe"})
AMVON_NAMES(amvon::MediaItem::Kind, {MediaItem::Kind::Image, "image"}, {MediaItem::Kind::Video, "video"}, {MediaItem::Kind::Audio, "audio"}, {MediaItem::Kind::Input, "input"})
AMVON_NAMES(amvon::DJRules::Ending, {DJRules::Ending::Next, "next"}, {DJRules::Ending::Back, "back"}, {DJRules::Ending::Stop, "stop"})
AMVON_NAMES(amvon::DJRules::Again, {DJRules::Again::End, "end"}, {DJRules::Again::Another, "another"})
AMVON_NAMES(amvon::Command::TimerCommand, {Command::TimerCommand::Start, "start"}, {Command::TimerCommand::Stop, "stop"}, {Command::TimerCommand::Reset, "reset"})
AMVON_NAMES(amvon::Command::PlaylistCommand, {Command::PlaylistCommand::Press, "press"}, {Command::PlaylistCommand::Play, "play"})
AMVON_NAMES(amvon::NDISignal::Alpha, {NDISignal::Alpha::None, "none"}, {NDISignal::Alpha::Straight, "straight"}, {NDISignal::Alpha::Premultiplied, "premultiplied"})
