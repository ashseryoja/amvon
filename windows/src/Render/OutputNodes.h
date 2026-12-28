#pragma once
#include "Motion.h"
#include "SlideParts.h"
#include <QColor>
#include <QImage>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSGGeometryNode>
#include <QSGMaterial>
#include <atomic>
#include <memory>

class QQuickShaderEffectSource;
class QSGTexture;

// The pieces an output is drawn with. What moves is moved by the thread that draws, frame by frame, without asking the main thread:
// a transition stays smooth while the program is busy with something else.

namespace amvon {

/// Something that moves by itself. Lives in the scene graph; all of it happens on the thread that draws.
class Mover {
public:
    virtual ~Mover() = default;
    /// Takes the place it has at this moment. True: ask again for the next frame.
    virtual bool move(double now) = 0;
};
/// The clock of a window and everything that moves in it.
class Stagehand : public QObject {
    Q_OBJECT
public:
    /// The one of this window, on the main thread.
    static Stagehand *of(QQuickWindow *w);
    struct Shared {
        QList<Mover *> movers;
        std::atomic<double> fixed{-1}, period{1.0 / 60};
        double last = 0;
        bool isMoving = false; ///< another frame follows at once. Of the thread that draws.
        double next();
        void add(Mover *m) { if (!movers.contains(m)) movers.append(m); }
        void remove(Mover *m) { movers.removeAll(m); }
    };
    std::shared_ptr<Shared> shared() const { return s; }
    /// Frames of this window show exactly this moment (`steadySeconds`), for pictures that are not drawn as they are seen. Negative: the clock again.
    void setTime(double t) { s->fixed = t; }
private:
    explicit Stagehand(QQuickWindow *w);
    void measure();
    QQuickWindow *window;
    std::shared_ptr<Shared> s = std::make_shared<Shared>();
};

/// A picture on a rectangle, with up to four soft edges. Several may show the same texture; whoever made it deletes it.
class PictureNode : public QSGGeometryNode {
public:
    PictureNode();
    void setTexture(QSGTexture *t, bool isOpaque = false);
    /// `source`: the part of the picture, 0…1.
    void setPlace(const QRectF &rect, const QRectF &source = {0, 0, 1, 1});
    void setOpacity(double v);
    /// Across and down: seen = x × ramp.x + y × ramp.y + ramp.z.
    void setRamp(int index, const QVector3D &v);
    void setRamp(int index, const Ramp &r, double left = 0, double scale = 1);
    /// The texture is drawn anew for every frame, by a layer.
    void setChanging(bool v) { setFlag(QSGNode::UsePreprocess, v); }
    void preprocess() override;
    struct Material;
private:
    Material *material;
    QSGGeometry shape;
    QRectF rect, source;
};

/// Something shown in an output layer: it arrives, stays and leaves. Its contents go into `body`, which has its size.
class MovingItem : public QQuickItem {
    Q_OBJECT
public:
    explicit MovingItem(QQuickItem *parent = nullptr);
    ~MovingItem() override;
    /// Covers everything below it, so a dissolve can keep the lower picture solid instead of dipping to black halfway.
    virtual bool isOpaque() const { return false; }
    /// Consists of things that cover each other. Such a layer fades as one picture, or the lower ones would shine through.
    virtual bool isStacked() const { return false; }
    void arrive(const Transition &t);
    void leave(const Transition &t, bool keepsSolid);
    /// Whether the last motion has been shown to its end.
    bool isDone() const;
    /// Back to the direct way of drawing, once nothing fades any more.
    void rest();
    void setPictureSize(const QSizeF &size);
    QQuickItem *body() const { return content; }
protected:
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *data) override;
private:
    struct Node;
    struct Progress { std::atomic<quint64> done{0}; };
    void setLayered(bool v);
    std::optional<Motion> in, out;
    QQuickItem *content;
    QQuickShaderEffectSource *layer = nullptr;
    std::shared_ptr<Progress> progress = std::make_shared<Progress>();
};

/// A slide, piece by piece: what the main thread hands to the scene graph.
struct SlidePicture {
    struct Part {
        QRectF region;                ///< on the canvas
        QList<Picture> pictures;      ///< one, or the tiles of scrolling text
        bool isShown = true;          ///< follows conditions
        bool isBuilt = true;          ///< follows builds
        std::optional<Motion> in, out;
        // Scrolling text
        bool scrolls = false;
        ProScroller scroller;
        QSizeF strip;
        double turn = 0, opacity = 1;
        quint64 run = 0;              ///< a new number starts from the beginning
    };
    QSizeF canvas{1920, 1080};
    /// Fills the whole output. `isPainted`: the first part has it already.
    std::optional<QColor> background;
    bool isPainted = false;
    QList<Part> parts;
};
class SlideItem : public QQuickItem {
    Q_OBJECT
public:
    explicit SlideItem(QQuickItem *parent = nullptr);
    void setPicture(const SlidePicture &p);
    const SlidePicture &picture() const { return now; }
    /// Something on it is moving or will soon.
    bool isMoving() const;
    /// Pixels per canvas unit for an output of this size, `ratio` pixels per point.
    static double pixelScale(const QSizeF &canvas, const QSizeF &size, double ratio) { return qMin(size.width() / canvas.width(), size.height() / canvas.height()) * ratio; }
protected:
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    void geometryChange(const QRectF &now, const QRectF &before) override;
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *data) override;
private:
    struct Node;
    SlidePicture now;
    double movesUntil = 0;
};

/// One picture, stretched over its place.
class PictureItem : public QQuickItem {
    Q_OBJECT
public:
    explicit PictureItem(QQuickItem *parent = nullptr);
    void setImage(const QImage &i);
    const QImage &image() const { return picture; }
protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *data) override;
private:
    QImage picture;
};
/// One colour.
class ColorItem : public QQuickItem {
    Q_OBJECT
public:
    explicit ColorItem(QQuickItem *parent = nullptr);
    void setColor(const QColor &c);
    const QColor &color() const { return fill; }
protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *data) override;
private:
    QColor fill = Qt::black;
};

} // namespace amvon
