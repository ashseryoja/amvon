#pragma once
#include "SignalFrame.h"
#include "Screens/Outputs/Presenter.h"
#include <mutex>

namespace amvon {

class SoundSource;

/// Sound that waits for its frame: as much of it is held back as the picture is delayed.
class SignalVoice {
public:
    void empty();
    /// Interleaved stereo.
    void add(const float *samples, int frames);
    /// Everything older than `seconds`, one channel after the other.
    std::vector<float> take(double seconds);
private:
    std::mutex lock;
    std::vector<float> held;
};

/// Sends the frames of one signal at an even pace on a thread of its own, so nothing the interface does can make the picture stutter.
/// Without a receiver it only stays visible in the network: no picture is drawn or sent. It ends by itself when this is deleted.
class SignalSender {
public:
    /// `wants` asks for the frame of a moment. A slow answer costs a repeated frame, not the pace. Its second value: there is no picture yet, so one is needed even when nothing changes.
    /// Both functions are called on the sender's thread.
    SignalSender(const QString &name, const QString &groups, SoundSource *sound, std::function<void(double, bool)> wants, std::function<void(const SignalState &)> changed);
    ~SignalSender();
    QString name() const;
    QString groups() const;
    void pace(int rateN, int rateD, int delay, bool sound);
    /// The newest picture; sent again and again until the next one comes.
    void offer(std::shared_ptr<SignalFrame> f);
    /// The next frame is drawn also when the screen stands still, because the signal itself changed.
    void refresh();
    struct Counts { int sent = 0, late = 0; };
    /// Frames sent, and how many of them left more than half a frame late.
    Counts counts() const;
    /// Before the program ends, so that receivers hear at once that the signals are gone.
    static bool waitForAll(int milliseconds);
private:
    struct Shared;
    std::shared_ptr<Shared> s;
};

} // namespace amvon
