#pragma once
#include "AudioInput.h"
#include "Core/Live.h"
#include <QAudioDecoder>
#include <QTimer>

namespace amvon {

struct TimecodeSettings {
    enum class Source { File, Input, Midi };
    static QString title(Source s) { return s == Source::File ? QStringLiteral("Audio file") : s == Source::Input ? QStringLiteral("Audio input") : QStringLiteral("MIDI timecode"); }
    Source source = Source::File;
    std::optional<QString> file, device;
    int channel = 0;
    std::optional<Timecode::Rate> rate;
    /// Whether the timeline that asks for it follows incoming time.
    bool isFollowed = true;
    template<class V, class S> static void fields(V &v, S &s) { v("source", s.source); v("file", s.file); v("device", s.device); v("channel", s.channel); v("rate", s.rate); v("isFollowed", s.isFollowed); }
    bool operator==(const TimecodeSettings &) const = default;
};

/// Reads timecode from one source at a time and tells where it is now.
class TimecodeService : public QObject {
    Q_OBJECT
public:
    enum class State { Off, Waiting, Locked, Problem };
    explicit TimecodeService(LiveState *live, QObject *parent = nullptr);
    ~TimecodeService() override;
    State state() const { return now; }
    const QString &problem() const { return trouble; }
    bool isOn() const { return now != State::Off; }
    const std::optional<Timecode> &current() const { return code; }
    /// Where the file is being read, 0…1.
    double progress() const { return part; }
    const TimecodeSettings &settings() const { return s; }
    void setSettings(const TimecodeSettings &v);
    void start();
    void stop();
    void midi(const MidiMessage &m);
    /// New time, in seconds since midnight. Nothing when the signal is gone.
    std::function<void(std::optional<double>)> followed;
signals:
    void stateChanged();
    void currentChanged();
    void progressChanged();
    void settingsChanged();
private:
    void set(State n, const QString &problem = {});
    void listen();
    void openFile();
    void readFile();
    void lost();
    void show(const Timecode &t);
    LiveState *live;
    TimecodeSettings s;
    State now = State::Off;
    QString trouble;
    std::optional<Timecode> code;
    double part = 0, lastShown = 0, fileStart = 0;
    QTimer patience, reading;
    MtcDecoder mtc;
    std::optional<LtcDecoder> ltc;
    std::unique_ptr<QAudioDecoder> file;
    double fileRead = 0; ///< seconds
    bool fileEnded = false;
    std::unique_ptr<AudioInput> input;
    int turn = 0;
};

} // namespace amvon

AMVON_NAMES(amvon::TimecodeSettings::Source, {TimecodeSettings::Source::File, "file"}, {TimecodeSettings::Source::Input, "input"}, {TimecodeSettings::Source::Midi, "midi"})
