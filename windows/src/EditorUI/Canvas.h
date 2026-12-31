#pragma once
#include "Commands.h"
#include "Render/Snapping.h"
#include "Surface.h"
#include <QBasicTimer>
#include <variant>

namespace amvon::editor {

/// What helps on the canvas, the same for every slide. Remembered between launches. In QML: `CanvasOptions`.
class CanvasOptions : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool showsGrid READ showsGrid WRITE setShowsGrid NOTIFY changed)
    /// Distance of grid lines in slide units.
    Q_PROPERTY(double gridStep READ gridStep WRITE setGridStep NOTIFY changed)
    Q_PROPERTY(bool snaps READ snaps WRITE setSnaps NOTIFY changed)
    Q_PROPERTY(bool showsRulers READ showsRulers WRITE setShowsRulers NOTIFY changed)
    Q_PROPERTY(bool showsGuides READ showsGuides WRITE setShowsGuides NOTIFY changed)
    Q_PROPERTY(bool showsSafeArea READ showsSafeArea WRITE setShowsSafeArea NOTIFY changed)
public:
    /// `kept`: write changes down for the next launch.
    CanvasOptions(QObject *parent, bool kept); // no default: QML would make one of its own instead of asking `create`
    static CanvasOptions *shared();
    static CanvasOptions *create(QQmlEngine *, QJSEngine *);
    bool showsGrid() const { return grid; }
    double gridStep() const { return step; }
    bool snaps() const { return snap; }
    bool showsRulers() const { return rulers; }
    bool showsGuides() const { return guides; }
    bool showsSafeArea() const { return safe; }
    void setShowsGrid(bool v) { put(grid, v, "grid"); }
    void setGridStep(double v) { put(step, qBound(2.0, v, 500.0), "gridStep"); }
    void setSnaps(bool v) { put(snap, v, "snaps"); }
    void setShowsRulers(bool v) { put(rulers, v, "rulers"); }
    void setShowsGuides(bool v) { put(guides, v, "guides"); }
    void setShowsSafeArea(bool v) { put(safe, v, "safeArea"); }
signals:
    void changed();
private:
    template<class T> void put(T &now, T v, const char *key) { if (now == v) return; now = v; store(key, v); emit changed(); }
    void store(const char *key, const QVariant &v);
    bool kept, grid = false, snap = true, rulers = true, guides = true, safe = false;
    double step = 60;
};

/// The canvas. The slide looks exactly like the output; everything else is drawn over it.
class CanvasItem : public SlideSurface {
    Q_OBJECT
    QML_NAMED_ELEMENT(SlideCanvas)
public:
    explicit CanvasItem(QQuickItem *parent = nullptr);
    void setOptions(CanvasOptions *o);
    CanvasOptions *options() const { return o; }
    bool takesCommands() const override { return true; }
    bool take(const KeyShortcut &s) override { return e && commands::run(s, e); }

    /// 0 fits the slide into the view.
    void zoom(double to, std::optional<QPointF> around = std::nullopt);
    bool fits() const { return isFitted; }
    Q_INVOKABLE void choose(const QString &id);

    // Gestures, in points of the view. Tests call them directly.
    void down(const QPointF &v, int clicks = 1, Qt::KeyboardModifiers m = {});
    void moved(const QPointF &v, Qt::KeyboardModifiers m = {});
    void up(const QPointF &v, Qt::KeyboardModifiers m = {});
    bool press(int key, Qt::KeyboardModifiers m = {});
    QList<std::pair<Handle, QPointF>> handles() const;
    std::optional<QPointF> rotationKnob() const;
    /// The object a click means, front first; one that is selected already goes before.
    std::optional<ProElement> hit(const QPointF &v) const;
    std::optional<int> pointInUse() const { return activePoint; }
    bool drop(const QMimeData *m, const QPointF &v);
protected:
    void paintOver(QPainter *p) override;
    void layoutSlide() override;
    void refreshed() override;
    bool isBusy() const override { return !std::holds_alternative<std::monostate>(drag); }
    void componentComplete() override;
    bool event(QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override { if (isSamePress(ulong(event->timestamp()))) event->accept(); else mousePressEvent(event); }
    void mouseUngrabEvent() override;
    void hoverMoveEvent(QHoverEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void timerEvent(QTimerEvent *event) override;
private:
    // One gesture at a time.
    struct Press { QPointF at; QString only; };
    struct Marquee { QPointF at; QSet<QString> keep; };
    struct Pan { QPointF at, was; };
    struct Move { QPointF at; ProSlide was; QRectF box; };
    struct Resize { Handle handle; QPointF grab; ProSlide was; QRectF box; double turn = 0; };
    struct Rotate { ProSlide was; QPointF center; double start = 0; };
    struct End { int index = 0; ProSlide was; };
    struct Guide { QString id; };
    struct Pen {};
    struct Freehand { QList<QPointF> points; };
    struct Point { int index = 0, part = 0; ProSlide was; QString id; };
    using Drag = std::variant<std::monostate, Press, Marquee, Pan, Move, Resize, Rotate, End, Guide, Pen, Freehand, Point>;
    void drags(const Press &d, const QPointF &v, const QPointF &p, Qt::KeyboardModifiers m, bool isFree, double within);
    void drags(const Marquee &d, const QPointF &v, const QPointF &p, Qt::KeyboardModifiers m, bool isFree, double within);
    void drags(const Pan &d, const QPointF &v, const QPointF &p, Qt::KeyboardModifiers m, bool isFree, double within);
    void drags(const Move &d, const QPointF &v, const QPointF &p, Qt::KeyboardModifiers m, bool isFree, double within);
    void drags(const Resize &d, const QPointF &v, const QPointF &p, Qt::KeyboardModifiers m, bool isFree, double within);
    void drags(const Rotate &d, const QPointF &v, const QPointF &p, Qt::KeyboardModifiers m, bool isFree, double within);
    void drags(const End &d, const QPointF &v, const QPointF &p, Qt::KeyboardModifiers m, bool isFree, double within);
    void drags(const Guide &d, const QPointF &v, const QPointF &p, Qt::KeyboardModifiers m, bool isFree, double within);
    void drags(const Freehand &d, const QPointF &v, const QPointF &p, Qt::KeyboardModifiers m, bool isFree, double within);
    void drags(const Point &d, const QPointF &v, const QPointF &p, Qt::KeyboardModifiers m, bool isFree, double within);
    void drawsPen(const QPointF &v, const QPointF &p);

    double ruler() const { return o->showsRulers() ? 20 : 0; }
    void keepInSight();
    void pan(const QPointF &d);
    void pressRuler(const QPointF &v);
    QList<ProElement> movable() const;
    QList<ProElement> under(const QPointF &v) const;
    Snapping targets(const QSet<QString> &without) const;
    void finishPen(bool closed);
    /// Handles a click while points are being edited; false when it hit nothing of the outline.
    bool points(const QString &id, const QPointF &v, int clicks);
    struct Near { int index; double t, away; };
    std::optional<Near> nearest(const ProElement &e, const QPointF &v) const;
    void toggleCurve(int i);
    bool deletePoint();
    void stopDragging();
    void showCursor();

    void paintLine(QPainter *p, bool vertical, double at, bool dashed = false) const;
    void paintAlignment(QPainter *p) const;
    void showNudge();
    bool isPlacing() const;
    void paintGrid(QPainter *p, const QRectF &seen) const;
    void paintObjects(QPainter *p) const;
    void paintKnob(QPainter *p, const QPointF &at, bool round = false, bool filled = true, double size = 8) const;
    void paintChip(QPainter *p, const QString &t, const QPointF &at) const;
    void paintPaths(QPainter *p) const;
    void paintRulers(QPainter *p) const;

    CanvasOptions *o = nullptr;
    bool isFitted = true;
    Drag drag;
    std::optional<QRectF> marquee;
    /// Lines the dragged object is on, in points of the slide.
    QList<double> snapX, snapY;
    /// Runs a moment after a step with the arrow keys, while the lines stay.
    QBasicTimer nudged;
    QString readout;
    QPointF pointer;
    QList<ProPathPoint> draft;
    std::optional<int> activePoint;
};

} // namespace amvon::editor
