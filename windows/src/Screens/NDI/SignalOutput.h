#pragma once
#include "Screens/Outputs/OutputSurface.h"
#include "SignalCanvas.h"
#include "SignalSender.h"

namespace amvon {

/// An output without a window: the picture of its screen goes out as an NDI signal.
class SignalOutput : public ShownOutput {
public:
    SignalOutput(const OutputPlan::Item &item, SoundSource *sound, std::function<void(const SignalState &)> state);
    ~SignalOutput() override;
    void update(const OutputPlan::Item &item) override;
    void show(std::optional<TestPattern> pattern) override;
    /// Size in pixels: that of the screen, or of the part this output has of it. Colour is shared by two pixels, so the width is even; two rows of the see-through part lie side by side, so the height is too.
    static QSize size(const OutputPlan::Item &item);
    int drawn() const { return canvas ? canvas->drawn() : 0; }
    SignalSender *sender() const { return mine.get(); }
private:
    /// What the threads of a signal know of each other. Everybody asks here first whether the other is still there.
    struct Board;
    void rebuild();
    void take();
    void connectSender();
    NDISignal signal() const { return now.target.ndi.value_or(NDISignal()); }
    QString name() const { return now.target.kind.name.isEmpty() ? now.title : now.target.kind.name; }
    OutputPlan::Item now;
    SoundSource *sound;
    std::function<void(const SignalState &)> state;
    std::shared_ptr<Board> board;
    std::unique_ptr<QObject> ear;
    std::unique_ptr<SignalCanvas> canvas;
    OutputSurface *surface = nullptr;   ///< of the canvas
    std::shared_ptr<SignalSender> mine;
    std::optional<TestPattern> pattern;
    QSize pixels;
    bool isBroken = false;              ///< no graphics device: nothing is sent
    NDISignal::Alpha alpha = NDISignal::Alpha::None;
    int number = 0;                     ///< of the sender: what an earlier one still says does not count
};

} // namespace amvon
