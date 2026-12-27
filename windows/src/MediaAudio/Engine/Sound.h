#pragma once
#include <QAudioBuffer>
#include <QAudioDevice>
#include <QByteArray>
#include <QObject>
#include <QString>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <thread>
#include <vector>
#include "Core/Feature.h"

namespace amvon {

/// Seconds on the clock shared by pictures, players and sound.
double hostNow();

namespace sound {
/// Everything is mixed as stereo at this rate, in blocks of a hundredth of a second.
inline constexpr int rate = 48000, block = 480;
/// Loudness for the progress of a fade: two of them that run against each other together sound equally loud all the way.
double loudness(double level);
} // namespace sound

/// The sound of a file, decoded in the background and kept. Every place can be reached at once, and loops and ends fall on the exact sample.
class SoundClip {
public:
    /// Longer files are played while they are read.
    static constexpr double longest = 15 * 60;
    static std::shared_ptr<SoundClip> open(const QString &path);
    /// Before the program ends: nothing is read any more.
    static void stopReading();
    enum class State { Opening, Reading, Ready, TooLong, Failed };
    State state() const { return state_.load(std::memory_order_acquire); }
    /// Frames that can be played.
    qint64 ready() const { return ready_.load(std::memory_order_acquire); }
    /// Frames in all. While the file is read this is what it says about itself.
    qint64 length() const { return state() == State::Ready ? ready() : length_.load(std::memory_order_relaxed); }
    /// Adds frames from `at` on to interleaved stereo, `gain` running from the first value to the second. What is not there is silent.
    void add(qint64 at, int frames, float *out, float from, float to) const;
    class Reader;
private:
    friend class Reader;
    SoundClip() = default;
    void append(const float *samples, int frames);
    // Sixteen bits with room for peaks above full scale, which loud files have: half the memory, and the noise stays 90 dB down.
    static constexpr int perPart = sound::rate;
    static constexpr float scale = 16384.0f;
    std::unique_ptr<std::unique_ptr<qint16[]>[]> parts;
    std::atomic<State> state_ = State::Opening;
    std::atomic<qint64> ready_ = 0, length_ = 0;
};

/// Brings sound from the clock of the computer to the clock of a sound card, which run a little apart, and to its rate.
class Resampler {
public:
    void prepare(double deviceRate);
    /// Appends stereo input.
    void feed(const float *samples, int frames);
    /// Frames of input that wait.
    double waiting() const { return double(input.size() / 2) - at; }
    /// Writes `frames` stereo frames; `drift` is added to the speed. False when the input ran out: the rest dies away.
    bool make(float *out, int frames, double drift);
    void reset();
    /// Leaves out input.
    void skip(double frames) { at += frames; }
private:
    static constexpr int taps = 32, phases = 256;
    std::vector<float> table, input;
    double at = taps / 2, step = 1;
    float last[2] = {0, 0};
};

/// Turns what players and microphones deliver, in any format, into stereo at 48 kHz.
class SoundConverter {
public:
    /// Valid until the next call.
    std::span<const float> convert(const QAudioBuffer &b);
    void reset();
private:
    std::vector<float> stereo, result;
    std::unique_ptr<Resampler> resampler;
    int rate = 0;
};

/// Sound that arrives from a player or a microphone while it plays. It is held for a moment, so that nobody hears when a piece comes a little late.
class SoundStream {
public:
    static constexpr double hold = 0.03;
    /// Interleaved stereo at 48 kHz. `media`: the place of the first frame in the file, or less than zero for sources without places.
    void push(const float *samples, int frames, double media = -1);
    /// Forgets what waits; what comes next begins at `media`.
    void restart(double media = -1);
    /// Drops everything until `restart`.
    void close();
    int pull(float *out, int frames, double now);
    int waiting() const { std::lock_guard l(m); return count; }
private:
    void drop(int frames);
    mutable std::mutex m;
    std::vector<float> ring = std::vector<float>(size_t(capacity) * 2);
    static constexpr int capacity = sound::rate * 3;
    int first = 0, count = 0, owed = 0;
    double from = -1, startAt = -1;
    bool isFresh = true, isClosed = false;
};

/// One thing that sounds. Told what to do from any thread, heard on the thread of the mixer.
class Voice {
public:
    explicit Voice(std::shared_ptr<SoundClip> c) : clip(std::move(c)) {}
    explicit Voice(std::shared_ptr<SoundStream> s) : stream(std::move(s)) {}
    /// Volume apart from fades. Small steps are smoothed.
    void setGain(double g) { std::lock_guard l(m); gain = g; }
    /// `level` runs evenly from where it is, or from `from`, to `to`. A fade to silence ends no later than the file does.
    void fade(std::optional<double> from, double to, double seconds);
    double level() const { return level_.load(); }
    void run(bool on);
    bool isRunning() const { std::lock_guard l(m); return running; }
    /// Clip only: goes on from this frame. `anew`: loops are counted from the beginning.
    void jump(qint64 frame, bool anew = false);
    /// Clip only: the part that plays. `times`: how often in all, nothing: without end. `overlap`: frames by which the end dissolves into the start.
    void setPart(qint64 in, qint64 out, std::optional<int> times, qint64 overlap);
    /// Clip only: the frame that is heard now.
    qint64 position() const { return position_.load(); }
    /// How often the part has begun again.
    int turns() const { return turns_.load(); }
    bool isAtEnd() const { return atEnd_.load(); }
    /// Falls silent without a click and leaves the mix.
    void finish();
    /// Where it is heard: an audio device, empty for the one the system uses.
    void setDevice(const QByteArray &id) { std::lock_guard l(m); card = id; }
    QByteArray device() const { std::lock_guard l(m); return card; }

    /// For the mixer. False when it is over.
    bool render(float *out, int frames, double now);
private:
    void clipInto(float *out, int frames);
    bool hasNext() const { return !times || rounds + 1 < *times; }
    mutable std::mutex m;
    QByteArray card;
    std::shared_ptr<SoundClip> clip;
    std::shared_ptr<SoundStream> stream;
    double gain = 1, heard = -1;
    double from = 1, to = 1;
    qint64 fadeLength = 0, faded = 0;
    bool running = false, over = false, fitsEnd = false;
    /// Short ramps against clicks: 1 is fully there.
    double edge = 0;
    float rest[2] = {0, 0};
    qint64 at = 0, in = 0, out = std::numeric_limits<qint64>::max(), overlap = 0, tailAt = 0;
    int rounds = 0, tailLeft = 0, tailFrom = 0;
    std::optional<int> times = 1;
    std::atomic<double> level_ = 1;
    std::atomic<qint64> position_ = 0;
    std::atomic<int> turns_ = 0;
    std::atomic<bool> atEnd_ = false;
    std::vector<float> own;
};

class SoundDevice;

/// Mixes everything Amvon plays on a thread of its own, so that a busy interface is never heard.
/// It goes by the clock of the computer, as the pictures do; every sound card follows with a resampler of its own.
class Mixer : public SoundSource {
public:
    /// `silent`: mixes as always, but opens no sound card.
    explicit Mixer(bool silent);
    ~Mixer() override;
    void add(const std::shared_ptr<Voice> &v);
    std::shared_ptr<void> listen(std::function<void(const float *samples, int frames)> receive) override;
    /// The loudest sample of the last moments, left and right.
    std::pair<float, float> peaks() const { return {left.load(), right.load()}; }
    bool isSilent() const { return silent; }
    /// The sound card that is used for an empty name has changed, or one was plugged in or pulled out.
    void devicesChanged();
private:
    struct Listeners { std::mutex m; QHash<quint64, std::shared_ptr<std::function<void(const float *, int)>>> all; quint64 next = 1; };
    void work();
    void mix(double now);
    const bool silent;
    std::shared_ptr<Listeners> listeners = std::make_shared<Listeners>();
    std::mutex m;
    std::condition_variable wake;
    std::vector<std::shared_ptr<Voice>> voices;
    bool stops = false, isAwake = false;
    std::atomic<float> left = 0, right = 0;
    std::vector<float> total, one;
    struct Bus { QByteArray id; std::shared_ptr<SoundDevice> device; std::vector<float> samples; double lastUse = 0; };
    std::vector<Bus> buses;
    std::unique_ptr<QThread> deviceThread;
    std::thread thread;
};

/// Waits exactly. `isSound`: makes the calling thread one that sound can rely on.
class SoundTimer {
public:
    explicit SoundTimer(bool isSound = true);
    ~SoundTimer();
    void waitUntil(std::chrono::steady_clock::time_point t);
private:
    [[maybe_unused]] void *timer = nullptr, *task = nullptr;
};

} // namespace amvon
