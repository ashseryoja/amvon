#pragma once
#include "Feed.h"
#include "Sound.h"
#include <QAudioBufferOutput>
#include <QMediaPlayer>
#include <QThread>
#include <QTimer>
#include <QVideoSink>

namespace amvon {

struct Link;
/// What moves in an item: sound that is kept in memory, or players that read the file while it plays. Told what to do on the main thread, and answers there.
class Source : public QObject {
    Q_OBJECT
public:
    /// The part of the file that plays. `times`: how often in all, nothing: without end. `overlap`: seconds by which the end dissolves into the start.
    struct Part {
        double in = 0, out = 0;
        std::optional<int> times = 1;
        double overlap = 0;
        bool operator==(const Part &) const = default;
    };
    virtual void open(const QString &path) = 0;
    virtual void setPart(const Part &p) = 0;
    /// Goes to a place and stays ready to start there at once. `anew`: loops are counted from the beginning.
    virtual void seek(double t, bool anew) = 0;
    virtual void run(bool on) = 0;
    virtual double position() const = 0;
    /// How often the part has begun again.
    virtual int turns() const = 0;
    virtual bool isAtEnd() const = 0;
    virtual void setGain(double g) = 0;
    virtual void fade(std::optional<double> from, double to, double seconds) = 0;
    virtual double level() const = 0;
    virtual void setDevice(const QByteArray &id) = 0;
    /// Ends it; nothing more is heard or shown.
    virtual void close() = 0;
signals:
    /// The length of the file is known, in seconds.
    void opened(double duration);
    /// It stands at its place and starts at once when told to.
    void ready();
    void failed();
};

/// Sound from memory: every place at once, loops and ends on the exact sample.
class ClipSource : public Source {
    Q_OBJECT
public:
    explicit ClipSource(Mixer *m) : mixer(m) {}
    ~ClipSource() override { close(); }
    void open(const QString &path) override;
    void setPart(const Part &p) override;
    void seek(double t, bool anew) override;
    void run(bool on) override;
    double position() const override { return voice ? double(voice->position()) / sound::rate : 0; }
    int turns() const override { return voice ? voice->turns() : 0; }
    bool isAtEnd() const override { return voice && voice->isAtEnd(); }
    void setGain(double g) override { gain = g; if (voice) voice->setGain(g); }
    void fade(std::optional<double> from, double to, double seconds) override { if (voice) voice->fade(from, to, seconds); }
    double level() const override { return voice ? voice->level() : 1; }
    void setDevice(const QByteArray &id) override { device = id; if (voice) voice->setDevice(id); }
    void close() override { watch.stop(); if (voice) voice->finish(); }
signals:
    /// Longer than what is kept in memory.
    void tooLong();
private:
    void look();
    Mixer *mixer;
    std::shared_ptr<SoundClip> clip;
    std::shared_ptr<Voice> voice;
    QTimer watch;
    bool isKnown = false, isReady = false, isAdded = false;
    double gain = 1;
    QByteArray device;
};

/// Players on a thread of their own, so that nothing the interface does can hold them up. One player reads the file however many outputs show it.
/// A loop of the whole file is left to the player, which joins its ends without a gap. For a loop inside the file, or one that dissolves, a second player waits at the start.
class ReelSource : public Source {
    Q_OBJECT
public:
    ReelSource(std::shared_ptr<SurfaceFeed> feed, Mixer *m, bool wantsVideo);
    ~ReelSource() override { close(); }
    void open(const QString &path) override;
    void setPart(const Part &p) override;
    void seek(double t, bool anew) override;
    void run(bool on) override;
    double position() const override;
    int turns() const override;
    bool isAtEnd() const override;
    void setGain(double g) override;
    void fade(std::optional<double> from, double to, double seconds) override;
    double level() const override;
    void setDevice(const QByteArray &id) override;
    void close() override;
    /// Before the program ends: waits until every player is gone.
    static void finishAll();
    /// Players that hold a file open now.
    static int players();
    class Reel;
private:
    std::shared_ptr<Link> link;
    Reel *reel = nullptr;
    QThread *thread = nullptr;
};

} // namespace amvon
