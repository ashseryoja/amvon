#pragma once
#include "OutputNodes.h"
#include "LiveValues.h"
#include "SlideParts.h"

namespace amvon {

/// One slide on air. It keeps the parts it was drawn in and draws again only those that change.
class SlideNode : public MovingItem {
    Q_OBJECT
public:
    explicit SlideNode(AppContext *context);
    bool isOpaque() const override { return hasContent && plan_.background && plan_.background->a >= 1; }
    bool isStacked() const override;
    /// What the content was made from; the output compares it to notice edits to a slide that is already on air.
    const std::optional<ProSlide> &source() const { return from; }
    const SlidePlan &plan() const { return plan_; }
    int step() const { return at; }
    /// `ratio` is pixels per point.
    void resize(const QSizeF &size, double ratio);
    /// Draws `slide` and shows it once every part is ready, all in one frame. `ready` runs just before that.
    void show(const ProSlide &slide, int step, const LiveValues &live, bool now, std::function<void()> ready = {});
    /// Draws the parts whose live values changed, and nothing else.
    void update(const LiveValues &live, bool now);
    /// Draws everything again that was drawn for another size.
    void sharpen(const LiveValues &live, bool now);
    /// Runs the builds up to `step`, one click at a time; going back jumps without animation.
    void advance(int step);
    bool isMoving() const { return canvas->isMoving(); }
    /// The pictures of the whole slide are still on their way.
    bool isDrawing() const { return drawing; }
    /// Draws a slide that is likely to come next, so that it appears without delay.
    static void prepare(const ProSlide &slide, const QSizeF &size, double ratio, const LiveValues &live, AppContext *context);
    struct Work { QList<PartJob> jobs; QSizeF strip; };
    static Work jobs(const SlidePlan::Part &p, const LiveContent &live, const SlidePlan &plan, double scale, AppContext *context, bool isGround = false);
private:
    struct State { LiveContent live; double scale = 0; bool isDrawing = false; };
    /// Whether the background is painted into the picture of the first part.
    static bool paintsGround(const SlidePlan &p) { return p.background && !p.parts.isEmpty() && p.parts.first().kind == SlidePlan::Part::Kind::Still && p.parts.first().element.isEmpty(); }
    static LiveContent content(const SlidePlan::Part &p, const ProSlide &s, const LiveValues &live);
    void draw(qsizetype part, const LiveContent &live, bool now);
    void place(qsizetype part, const QList<Picture> &pictures, const QSizeF &strip, double scale);
    void runBuilds(int step);
    double pixels() const { return SlideItem::pixelScale(plan_.canvas, size(), ratio); }

    AppContext *context;
    SlideItem *canvas;
    SlidePlan plan_;
    SlidePicture picture;
    QList<State> states;
    std::optional<ProSlide> from;
    bool hasContent = false, drawing = false;
    int at = 0, generation = 0;
    double ratio = 1;
};

/// A picture, video or camera. Its item comes from the media module; every output has its own.
class MediaNode : public MovingItem {
    Q_OBJECT
public:
    MediaNode(bool isSolid, bool isStacked) : solid(isSolid), stacked(isStacked) {}
    bool isOpaque() const override { return solid; }
    bool isStacked() const override { return stacked; }
    /// Something of its own moves in it: a video, a camera.
    std::function<bool()> moves;
private:
    bool solid, stacked;
};

/// The things of one output layer, bottom to top. Everything that changes at once appears in the same frame.
class LayerStack : public QQuickItem {
    Q_OBJECT
public:
    struct Shown { QString id; MovingItem *item = nullptr; };
    using Timing = std::function<Transition(const QString &id)>;
    explicit LayerStack(QQuickItem *parent) : QQuickItem(parent) {}
    const QList<Shown> &shown() const { return all; }
    const QList<QPointer<MovingItem>> &leaving() const { return gone; }
    MovingItem *item(const QString &id) const { for (const auto &s : all) if (s.id == id) return s.item; return nullptr; }
    void commit(const QList<Shown> &wanted, bool animated, const Timing &entering, const Timing &leaving);
    /// A transition is on its way.
    bool isMoving() const;
private:
    void remove(MovingItem *i);
    void settle(MovingItem *i, double length, int tries = 0);
    QList<Shown> all;
    QList<QPointer<MovingItem>> gone;
    double movesUntil = 0;
};

} // namespace amvon
