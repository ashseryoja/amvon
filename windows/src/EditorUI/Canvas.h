#pragma once
#include "Commands.h"
#include "Gestures.h"
#include <QBasicTimer>

namespace amvon::editor {

/// The canvas. The slide looks exactly like the output; everything else is drawn over it.
/// It keeps the slide in its place, takes what comes from mouse and keyboard, and leaves the rest to its parts.
class CanvasItem : public SlideSurface {
    Q_OBJECT
    QML_NAMED_ELEMENT(SlideCanvas)
public:
    /// Without `options` those of the program.
    explicit CanvasItem(QQuickItem *parent = nullptr, CanvasOptions *options = nullptr);
    CanvasOptions *const options;
    const Grips grips{this};
    bool takesCommands() const override { return true; }
    bool take(const KeyShortcut &s) override { return e && commands::run(s, e); }

    /// 0 fits the slide into the view.
    void zoom(double to, std::optional<QPointF> around = std::nullopt);
    bool fits() const { return isFitted; }
    Q_INVOKABLE void choose(const QString &id);

    // The left button, in points of the view. Tests call these directly.
    void down(const QPointF &v, int clicks = 1, Qt::KeyboardModifiers m = {});
    void moved(const QPointF &v, Qt::KeyboardModifiers m = {});
    void up(const QPointF &v);
    bool press(int key, Qt::KeyboardModifiers m = {});
    bool drop(const QMimeData *m, const QPointF &v);
protected:
    void paintOver(QPainter *p) override;
    void layoutSlide() override;
    void refreshed() override;
    bool isBusy() const override { return panning || hand.isBusy(); }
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
    void keepInSight();
    void pan(const QPointF &to);
    void stopDragging();
    /// After a step with the arrow keys the lines stay for a moment.
    void showNudge();
    void showCursor();

    Alignment lines{this, options};
    OutlineEditing outlines{this, &grips};
    Gestures hand{this, options, &grips, &outlines, &lines};
    bool isFitted = true;
    /// The middle button moves the slide: where it was pressed, and where the slide was.
    struct Pan { QPointF at, was; };
    std::optional<Pan> panning;
    QBasicTimer nudged;
    QPointF pointer;
};

} // namespace amvon::editor
