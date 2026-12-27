#pragma once
#include "Automation/Midi/MidiMessage.h"
#include <array>
#include <cstdint>

namespace amvon {

/// Hours, minutes, seconds and frames as written on tape.
struct Timecode {
    enum class Rate { Film23976, Film24, Pal25, NtscDrop, Ntsc2997, Video30 };
    static const QList<Rate> &rates();
    static int framesOf(Rate r);
    static double perSecond(Rate r);
    static QString title(Rate r);

    int hours = 0, minutes = 0, seconds = 0, frames = 0;
    Rate rate = Rate::Video30;

    static Timecode fromCount(qint64 count, Rate r);
    static Timecode fromTime(double seconds, Rate r);
    /// Reads `1:02:03:04`, `02:03` or `90`.
    static std::optional<Timecode> parse(const QString &text, Rate r);
    /// Frames since midnight. Drop frame skips two numbers a minute, except every tenth.
    qint64 count() const;
    /// Real seconds since midnight.
    double time() const { return double(count()) / perSecond(rate); }
    bool isValid() const;
    QString text() const;
    bool operator==(const Timecode &) const = default;
};

/// Decodes linear timecode, the kind recorded as sound. One zero crossing per bit is a 0, two are a 1; sixteen fixed bits end each frame.
class LtcDecoder {
public:
    struct Frame { Timecode timecode; qint64 end; /*!< samples consumed when the frame ended */ };
    /// No rate: it is worked out from the signal.
    explicit LtcDecoder(double sampleRate, std::optional<Timecode::Rate> rate = {}) : rate(rate), sampleRate(sampleRate), bit(sampleRate / 2200) {}
    QList<Frame> read(const float *samples, qsizetype count);
    QList<Frame> read(const QList<float> &samples) { return read(samples.constData(), samples.size()); }
private:
    std::optional<Frame> crossing(double distance);
    std::optional<Frame> push(int b);
    std::optional<Timecode::Rate> rate;
    double sampleRate, bit, since = 0;
    bool high = false, half = false;
    float peak = 0;
    qint64 position = 0;
    std::uint64_t low = 0;
    std::uint16_t sync = 0;
    int bits = 0;
    std::optional<qint64> lastEnd;
    std::optional<double> length;
};

/// Puts MIDI timecode together: eight quarter frames, or one full message when the sender jumps.
class MtcDecoder {
public:
    struct Time { Timecode timecode; bool isRunning; };
    /// The time now, not when the first piece was sent.
    std::optional<Time> read(const MidiMessage &m);
private:
    std::array<int, 8> pieces{};
    int next = 0;
};

} // namespace amvon

AMVON_NAMES(amvon::Timecode::Rate, {Timecode::Rate::Film23976, "film23976"}, {Timecode::Rate::Film24, "film24"}, {Timecode::Rate::Pal25, "pal25"}, {Timecode::Rate::NtscDrop, "ntscDrop"}, {Timecode::Rate::Ntsc2997, "ntsc2997"}, {Timecode::Rate::Video30, "video30"})
