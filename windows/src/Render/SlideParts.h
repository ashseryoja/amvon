#pragma once
#include "LiveValues.h"
#include <QColor>
#include <QFileSystemWatcher>
#include <QHash>
#include <QImage>
#include <functional>

// What a picture on air is made of. The outputs draw slides piece by piece, on threads of their own, and keep what was drawn.

namespace amvon {

/// What an object shows at this moment. Two equal values draw the same picture.
struct LiveContent {
    std::optional<RichText> text;
    std::optional<ProColor> fill;
    /// The slide to draw inside the object, for "picture of the current or next slide".
    std::optional<ProSlide> slide;
    bool isVisible = true;
    bool operator==(const LiveContent &) const = default;
};

/// A slide cut into the pieces that can change on their own. Everything that never changes shares one picture;
/// live text, conditions, builds and scrolling text get their own, so a running timer redraws only itself.
struct SlidePlan {
    struct Part {
        enum class Kind { Still, Live, Ticker };
        Kind kind = Kind::Still;
        QList<ProElement> elements;
        /// Where it sits on the canvas, measured from the top left.
        QRectF region;
        /// Set when the piece is a single object that appears, disappears or changes by itself.
        QString element;
    };
    ProSlide slide;
    QSizeF canvas{1920, 1080};
    std::optional<ProColor> background;
    QList<Part> parts;
    BuildSchedule builds;
    bool followsClock = false, isLive = false;
    SlidePlan() = default;
    explicit SlidePlan(const ProSlide &s);
    /// The area an object may paint: its turned frame, plus room for outline and shadow, cut to the canvas.
    static QRectF region(const ProElement &e, const QSizeF &canvas);
};

/// A drawn piece and its place on the canvas.
struct Picture {
    QImage image;
    QRectF frame;
    bool isEmpty() const { return image.isNull(); }
};

/// Everything a background thread needs to draw one part.
struct PartJob {
    SlidePlan::Part part;
    QSizeF canvas;
    /// Pixels per canvas unit.
    double scale = 1;
    LiveContent live;
    /// Where media files really are; looked up beforehand because that belongs to the main thread.
    QHash<QUrl, QString> files;
    /// Painted under the part, when the whole slide is one picture.
    std::optional<ProColor> ground;
    /// Whole pixels, so text is not blurred by a shift of half a pixel.
    QRect pixels() const;
    Picture draw() const;
};

/// Pictures drawn recently. Two outputs of one screen share them, and the next slide is drawn ahead of time.
namespace rendercache { void clear(); }

/// How long drawing takes, for the settings page and tests. In milliseconds: drawing in the background, and work on the main thread, which has to stay below one frame.
class RenderStatistics {
public:
    struct Summary { double lastDraw = 0, slowestDraw = 0, slowestMain = 0; int count = 0; };
    static void drew(double seconds);
    static void blocked(double seconds);
    static Summary summary();
    static void reset();
    /// Counts the time until the end of the block as work on the main thread.
    struct Main { Main(); ~Main(); private: double begin; };
};

namespace renderqueue {
/// Does all jobs and hands the results over on the main thread, or right away when `now` is set. Nothing comes when `owner` is gone by then.
void run(const QList<std::function<Picture()>> &jobs, bool now, QObject *owner, std::function<void(const QList<Picture> &)> done);
/// The same for jobs that draw parts.
void run(const QList<PartJob> &jobs, bool now, QObject *owner, std::function<void(const QList<Picture> &)> done);
/// Work for a moment when nothing else has to be drawn.
void later(std::function<void()> work);
}

/// Themes and stored slides, read once and kept until their source changes.
class ThemeSource : public QObject {
    Q_OBJECT
public:
    static ThemeSource *shared();
    std::optional<ProSlide> slide(const std::optional<ThemeReference> &r, const Workspace &ws);
    /// `look`: what verses wear instead of the style of the screen. Works on any thread.
    static ProSlide apply(const std::optional<ProSlide> &theme, const ProSlide &slide, bool fits = false, const std::optional<ProSlide> &look = std::nullopt);
    static std::optional<ProSlide> decode(const QByteArray &d);
signals:
    /// A theme in use was changed on the disk, by the editor or another program.
    void changed();
private:
    ThemeSource();
    struct Kept { qint64 stamp = 0; std::optional<ProTheme> theme; };
    QHash<QString, Kept> themes;
    QFileSystemWatcher watcher;
};

} // namespace amvon
