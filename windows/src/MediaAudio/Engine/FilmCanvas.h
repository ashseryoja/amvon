#pragma once
#include <QObject>
#include <QSize>
#include <QVideoFrame>
#include <QVideoFrameFormat>
#include <functional>
#include <memory>

class QQuickItem;

namespace amvon {

/// Draws a screen for a recording: a frame at every tick of its rate, on a thread and with a graphics device of its own, so that neither a busy interface nor an output holds it up, and it holds up nobody.
class FilmCanvas : public QObject {
    Q_OBJECT
public:
    /// `took` gets every frame with its number, on the drawing thread; `tick` runs there after every one.
    struct Taker { std::function<void(const QVideoFrame &, qint64 number)> took; std::function<void()> tick; };
    FilmCanvas(const QSize &pixels, int rate, Taker t);
    /// The form of the frames. Encoders of Windows do not write into the file which table of colours was used, and players then go by the size: so does this.
    static QVideoFrameFormat format(const QSize &pixels, int rate);
    ~FilmCanvas() override;
    /// What is to be drawn goes in here. Items count in pixels.
    QQuickItem *root() const;
    /// Frame number 0 belongs to this moment of `hostNow`. Call it once `ready` came.
    void start(double begin);
    /// The frame that is being drawn is the last one: `stopped` comes after it.
    void stop();
    /// Frames there was no time for.
    int missed() const;
signals:
    void ready();
    void stopped();
    /// The computer has no graphics device for it, or lost it.
    void failed();
private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace amvon
