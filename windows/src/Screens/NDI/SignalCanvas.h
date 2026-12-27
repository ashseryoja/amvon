#pragma once
#include "SignalFrame.h"
#include <QObject>
#include <functional>

class QQuickItem;

namespace amvon {

/// Draws items into frames for a signal, on a thread of its own and with a graphics device of its own: neither a busy interface nor another output can hold it up.
/// Movements go on without the main thread. It is needed only for the moment in which changes are handed over.
class SignalCanvas : public QObject {
    Q_OBJECT
public:
    /// `done` gets every finished frame, on the drawing thread.
    SignalCanvas(const QSize &pixels, NDISignal::Alpha alpha, std::function<void(std::shared_ptr<SignalFrame>)> done);
    /// Waits for the frame that is being drawn.
    ~SignalCanvas() override;
    /// Put what is to be drawn in here once it is ready. Items count in pixels.
    QQuickItem *root() const;
    bool isReady() const;
    /// Asks for the picture of a moment. Nothing is drawn when it would look like the last one, except `anyway`. From any thread.
    void want(double time, bool anyway);
    /// Pictures that were turned into frames. Stays where it is while nothing on the screen changes.
    int drawn() const;
signals:
    void ready();
    /// The computer has no graphics device for it, or lost it: the driver was changed or started anew. This one is of no use any more.
    void failed(bool wasReady);
private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace amvon
