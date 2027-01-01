#pragma once
#include "RichText.h"
#include "Core/SlideActions.h"
#include <QImage>
#include <QPainterPath>
#include <QTransform>

class QPainter;
class QMimeData;

namespace amvon {

/// Draws slides into bitmaps. Used by thumbnails, previews, outputs, exports and tests alike, so they always agree. Works on any thread.
class SlideRenderer {
public:
    /// Live text for an element, or nothing to use what is stored.
    std::function<std::optional<RichText>(const ProElement &)> liveText;
    std::function<bool(const ProElement &)> isVisible = [](const ProElement &e) { return !e.isHidden(); };
    std::function<QImage(const ProMedia &)> image;
    bool drawsBackground = true;
    /// Leaves out an object's words, for example while they are being typed in place.
    std::function<bool(const ProElement &)> hidesText;

    SlideRenderer();
    QImage draw(const ProSlide &slide, const QSize &pixels) const;
    /// Into a rectangle of `size` at the painter's origin.
    void draw(const ProSlide &slide, QPainter *p, const QSizeF &size) const;
    void draw(const ProElement &e, QPainter *p, const QSizeF &canvas) const;

    /// Rotation and mirroring of an object around its middle, in slide coordinates.
    static QTransform transform(const ProElement &e, const QRectF &f);
    /// An object's outline inside `f`, in slide coordinates.
    static QPainterPath path(const ProElement &e, const QRectF &f);
    static QPainterPath path(const QList<ProPathPoint> &points, bool closed, const QRectF &f);
    /// Places a picture in `f` the way its settings ask: fit, fill or stretch, alignment, crop, turns and mirroring.
    static void drawPicture(QPainter *p, const QImage &image, const ProMedia &m, const QRectF &f);
};

/// Pictures by file, decoded once. Safe on every thread.
class ImageCache {
public:
    static ImageCache &shared();
    /// Decodes at most 4K, which keeps large photos from exhausting memory. Turned the way the camera held it. Of a video: a still, never from what is cut off before `start`, in seconds.
    QImage image(const QString &path, double start = 0);
    /// The picture of media in a slide. `files`: see `AppContext::files`.
    QImage image(const ProMedia &m, const QHash<QUrl, QString> &files);
    /// The same picture with half, a quarter … of its pixels when it is drawn so much smaller. `scale`: pixels on the screen for each of its own.
    QImage reduced(const QImage &image, double scale);
    /// Files that were put in the place of others, or came back, since they were read here are read anew. True when there were any; their pictures drawn before are out of date.
    /// One that went away keeps its picture: what is on air must not lose it. Asks for every file, so not on the main thread.
    bool lookAgain();
    /// A picture from a video, a moment after its start because many begin black. MediaAudio sets how.
    std::function<QImage(const QString &path, double start)> videoFrame;
    /// The first page of a PDF, on white: chord charts on stage screens. Interchange sets how.
    std::function<QImage(const QString &path)> documentPage;
private:
    struct Private;
    ImageCache();
    std::unique_ptr<Private> d;
};

namespace mediafiles {
/// Pixels of a picture or of a video's first frame, turned the right way.
std::optional<ProSize> size(const QString &path, MediaItem::Kind kind);
inline std::optional<ProSize> size(const MediaItem &m) { return size(m.path, m.kind); }
}

/// The "common style": shows any slide in the look of a theme slide without touching the song file. Rules: SPEC.md 10b.
namespace theming {
ProSlide apply(const std::optional<ProSlide> &theme, const ProSlide &slide);
/// Like `apply`, for words of any length, as Bible verses are. They get smaller until they fit, and take a place that people see:
/// a style may keep a text box outside the picture to hide the second language of songs. Texts without a place of their own share the first one.
ProSlide fit(const std::optional<ProSlide> &theme, const ProSlide &slide);
/// The names of the boxes in a look for Bible verses.
inline const QString verse = QStringLiteral("Verse"), reference = QStringLiteral("Reference");
/// Tells how many times too high texts are for the box of the verse when the letters are as small as the look lets them be. Empty function: the look has no such limit, everything fits.
std::function<double(const QStringList &)> excess(const ProSlide &look, bool across = false);
/// Bible verses in a look of their own: the reference goes to its box, all other words share the box of the verse. Shapes and background come from the look.
ProSlide scripture(const ProSlide &look, const ProSlide &slide);
/// Theme attributes everywhere, except where a part of the text differs from the rest of its own box.
RichText restyle(const RichText &text, const TextStyle &like);
/// Takes over how another object looks and moves, and with `place` where it stands. Words, name, identity, live links and unfamiliar data stay.
void adoptStyle(ProElement &e, const ProElement &of, bool place = true);
}

/// Slides on the clipboard or in a drag, with the groups they came from. Whoever has slides to give writes one, and they can be pasted into any presentation. JSON as on the Mac.
struct SlideClip {
    struct Part {
        QByteArray group;
        QList<QByteArray> cues;
        bool isWholeGroup = false;
        template<class V, class S> static void fields(V &v, S &s) { v("group", s.group); v("cues", s.cues); v("isWholeGroup", s.isWholeGroup); }
        bool operator==(const Part &) const = default;
    };
    QList<Part> parts;
    template<class V, class S> static void fields(V &v, S &s) { v("parts", s.parts); }
    int count() const { int n = 0; for (const auto &p : parts) n += int(p.cues.size()); return n; }
    QList<ProCue> cues() const;
    static std::optional<SlideClip> of(const QStringList &cueIDs, const ProPresentation &p);
    /// Slides that belong to no presentation yet. `name`: of their group, where they need one.
    static std::optional<SlideClip> of(const QList<ProCue> &cues, const QString &name);
    static bool isIn(const QMimeData *m);
    static std::optional<SlideClip> read(const QMimeData *m);
    /// `words`: what other programs and text fields get. Nothing: the words of the slides.
    QMimeData *mimeData(const std::optional<QString> &words = std::nullopt) const;
    /// The words alone, for pasting into other programs.
    QString text() const;
    bool operator==(const SlideClip &) const = default;
};
/// The same slide with identifiers of its own. References inside the slide, such as the order of builds, follow; those to macros, looks and other outside things stay.
ProCue copyOf(const ProCue &c);

} // namespace amvon
