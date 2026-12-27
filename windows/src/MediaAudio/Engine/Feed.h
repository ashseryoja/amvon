#pragma once
#include "Core/Feature.h"
#include <QImage>
#include <QPointer>
#include <QQuickItem>
#include <QVideoFrame>
#include <QVideoSink>
#include <atomic>
#include <memory>
#include <mutex>

namespace amvon {

/// The picture of one item that plays. Frames arrive once and go to every output, preview and signal that shows the item.
class SurfaceFeed : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    /// "fit", "fill", "stretch" or "fitWithBlur".
    Q_PROPERTY(QString scaling READ scaling NOTIFY lookChanged)
    Q_PROPERTY(bool flipHorizontal READ flipHorizontal NOTIFY lookChanged)
    Q_PROPERTY(bool flipVertical READ flipVertical NOTIFY lookChanged)
    Q_PROPERTY(bool hasEffects READ hasEffects NOTIFY lookChanged)
    Q_PROPERTY(qreal brightness READ brightness NOTIFY lookChanged)
    Q_PROPERTY(qreal contrast READ contrast NOTIFY lookChanged)
    Q_PROPERTY(qreal saturation READ saturation NOTIFY lookChanged)
    Q_PROPERTY(qreal hue READ hue NOTIFY lookChanged)
    Q_PROPERTY(qreal blur READ blur NOTIFY lookChanged)
    Q_PROPERTY(qreal monochrome READ monochrome NOTIFY lookChanged)
    Q_PROPERTY(qreal sepia READ sepia NOTIFY lookChanged)
    Q_PROPERTY(qreal vignette READ vignette NOTIFY lookChanged)
    Q_PROPERTY(qreal tintAmount READ tintAmount NOTIFY lookChanged)
    Q_PROPERTY(QColor tint READ tint NOTIFY lookChanged)
    /// Of the picture as people see it: turned the right way, with square pixels.
    Q_PROPERTY(QSizeF size READ size NOTIFY sizeChanged)
    Q_PROPERTY(bool isStill READ isStill NOTIFY stillChanged)
    Q_PROPERTY(QImage still READ still NOTIFY stillChanged)
    Q_PROPERTY(bool hasPicture READ hasPicture NOTIFY pictureCame)
    /// A loop whose end dissolves into its start, or that begins in the middle of the file, comes from two players in turn. `top` is the one above. It comes in over `dissolve` seconds, of which `blendNow` part is over.
    Q_PROPERTY(bool isDouble READ isDouble NOTIFY doubleChanged)
    Q_PROPERTY(int top READ top NOTIFY blendChanged)
    Q_PROPERTY(qreal dissolve READ dissolve NOTIFY blendChanged)
    /// Lies on black, so that nothing looks through beside it.
    Q_PROPERTY(bool isOpaque MEMBER opaque CONSTANT)
public:
    /// Players hold it on their threads; it goes on the one it was made on.
    static std::shared_ptr<SurfaceFeed> make(const MediaItem &i) { return std::shared_ptr<SurfaceFeed>(new SurfaceFeed(i), [](SurfaceFeed *f) { f->deleteLater(); }); }
    explicit SurfaceFeed(const MediaItem &i, QObject *parent = nullptr) : QObject(parent), item(i) {}
    void update(const MediaItem &i);
    /// A frame of player 0 or 1, on any thread.
    void push(int slot, const QVideoFrame &f);
    /// Main thread. A new picture of the same size only replaces the pixels, as in a GIF.
    void setStill(const QImage &i);
    void setSize(const QSizeF &s) { if (s == size_ || s.isEmpty()) return; size_ = s; emit sizeChanged(); }
    void setDouble(bool on) { if (on == double_) return; double_ = on; emit doubleChanged(); }
    void setTop(int slot, double seconds);
    /// Shows this until the first picture of its own is there: a cut then never goes through black.
    void hold(const std::shared_ptr<SurfaceFeed> &previous);

    /// Every frame of the player goes to `sink` too, beginning with the last one.
    void attach(int slot, QVideoSink *sink);
    void detach(QVideoSink *sink);
    /// What is seen now. For tests and small pictures; slow for video.
    QImage shown() const;
    /// Sinks that get the frames.
    int listeners() const { std::lock_guard l(m); int n = 0; for (const auto &s : sinks) n += int(s.size()); return n; }
    qint64 frames() const { std::lock_guard l(m); return count; }

    QString scaling() const { return json::name(item.scaling); }
    bool flipHorizontal() const { return item.settings().flipHorizontal; }
    bool flipVertical() const { return item.settings().flipVertical; }
    bool hasEffects() const { return !item.settings().effects.isNeutral(); }
    qreal brightness() const { return item.settings().effects.brightness; }
    qreal contrast() const { return item.settings().effects.contrast; }
    qreal saturation() const { return item.settings().effects.saturation; }
    qreal hue() const { return item.settings().effects.hue; }
    qreal blur() const { return item.settings().effects.blur; }
    qreal monochrome() const { return item.settings().effects.monochrome; }
    qreal sepia() const { return item.settings().effects.sepia; }
    qreal vignette() const { return item.settings().effects.vignette; }
    qreal tintAmount() const { return item.settings().effects.tintAmount; }
    QColor tint() const { const auto c = item.settings().effects.tint; return QColor::fromRgbF(float(c.r), float(c.g), float(c.b)); }
    QSizeF size() const { return size_; }
    bool isStill() const { return !still_.isNull(); }
    QImage still() const { return still_; }
    bool hasPicture() const { return has; }
    bool isDouble() const { return double_; }
    int top() const { return top_; }
    qreal dissolve() const { return dissolve_; }
    Q_INVOKABLE qreal blendNow() const;
    std::shared_ptr<SurfaceFeed> held() const { return before; }
    bool opaque = false;
signals:
    void lookChanged();
    void sizeChanged();
    void stillChanged();
    void pictureCame();
    void doubleChanged();
    void blendChanged();
private:
    MediaItem item;
    QSizeF size_;
    QImage still_;
    std::shared_ptr<SurfaceFeed> before;
    mutable std::mutex m;
    QVideoFrame last[2];
    QList<QVideoSink *> sinks[2];
    qint64 count = 0;
    std::atomic<bool> has = false;
    bool double_ = false;
    int top_ = 0;
    double dissolve_ = 0, since = 0;
};

/// Shows one feed in one window. `Surface.qml` lays out what is inside.
class SurfaceItem : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(amvon::SurfaceFeed *feed READ feed CONSTANT)
public:
    explicit SurfaceItem(QQuickItem *parent = nullptr) : QQuickItem(parent) {}
    ~SurfaceItem() override;
    SurfaceFeed *feed() const { return feed_.get(); }
    void setFeed(std::shared_ptr<SurfaceFeed> f) { feed_ = std::move(f); }
    /// Lets the frames of a player into a video output of this item.
    Q_INVOKABLE void attach(int slot, QVideoSink *sink);
    /// Makes an item that fills `parent`.
    static QQuickItem *make(const std::shared_ptr<SurfaceFeed> &f, QQuickItem *parent);
private:
    std::shared_ptr<SurfaceFeed> feed_;
    QList<QVideoSink *> own;
};

/// A still picture, smooth at every size.
class StillView : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QImage image READ image WRITE setImage NOTIFY imageChanged)
public:
    explicit StillView(QQuickItem *parent = nullptr) : QQuickItem(parent) { setFlag(ItemHasContents); }
    QImage image() const { return picture; }
    void setImage(const QImage &i) { if (i.cacheKey() == picture.cacheKey()) return; picture = i; isNew = true; emit imageChanged(); update(); }
signals:
    void imageChanged();
protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
    void geometryChange(const QRectF &now, const QRectF &before) override { QQuickItem::geometryChange(now, before); update(); }
private:
    QImage picture;
    bool isNew = false;
};

/// Pictures from files, for any thread.
namespace stills {
/// Turned the way the camera held it, in the colours of a screen, no larger than `side` pixels.
QImage load(const QString &path, int side = 7680);
struct Animation { QList<QImage> frames; QList<int> delays; };
/// The frames of a moving picture (GIF, WebP, APNG has none here), empty for others and for ones too large to keep.
Animation animation(const QString &path);
}

} // namespace amvon
