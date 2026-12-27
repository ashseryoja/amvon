#pragma once
#include <QImage>
#include <QSize>
#include <memory>

class QQuickItem;
class QQuickWindow;

namespace amvon {

/// Draws items into pictures at a chosen moment, movement included, without any window on a screen. For stills and tests: every picture waits for the graphics processor.
/// Everything happens on the main thread.
class FrameRenderer {
public:
    /// Pixels; items count in the same units.
    explicit FrameRenderer(const QSize &pixels);
    ~FrameRenderer();
    /// False when the computer has no usable graphics device.
    bool isReady() const;
    /// Put what is to be drawn in here.
    QQuickItem *root() const;
    QQuickWindow *window() const;
    /// What is there at `time`, on the clock of `steadySeconds`.
    QImage image(double time);
private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace amvon
