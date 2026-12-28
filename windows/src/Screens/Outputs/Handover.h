#pragma once
#include <QObject>
#include <QTimer>
#include <memory>

class QQuickWindow;

namespace amvon {

/// Hands the changes of a window to the thread that draws it without waiting for its display.
///
/// By itself Qt holds the main thread until the drawing thread is through with the frame it is at, and that one waits for the display: up to a sixtieth of a second, for every output one after the other.
/// Here the drawing thread says when it has a moment, right after a frame, and the main thread comes then. A change is seen in the frame it would have been in anyway.
class Handover : public QObject {
public:
    /// Belongs to the window. Does nothing where windows are drawn by the main thread itself.
    explicit Handover(QQuickWindow *w);
    bool eventFilter(QObject *o, QEvent *e) override;
private:
    struct Shared;
    void come();
    void pass();
    QQuickWindow *window;
    std::shared_ptr<Shared> s;
    QTimer late;            ///< Whatever happens to the drawing thread, no change waits longer than this.
    bool isPassing = false;
};

} // namespace amvon
