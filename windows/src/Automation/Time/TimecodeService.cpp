#include "TimecodeService.h"
#include "Core/DayTime.h"
#include <QAudioBuffer>
#include <QFileInfo>
#include <QUrl>

namespace amvon {

TimecodeService::TimecodeService(LiveState *live, QObject *parent) : QObject(parent), live(live)
{
    patience.setSingleShot(true);
    patience.setInterval(500);
    connect(&patience, &QTimer::timeout, this, &TimecodeService::lost);
    reading.setTimerType(Qt::PreciseTimer);
    reading.setInterval(20);
    connect(&reading, &QTimer::timeout, this, &TimecodeService::readFile);
}
TimecodeService::~TimecodeService() = default;

void TimecodeService::set(State n, const QString &problem)
{
    if (n == now && problem == trouble) return;
    now = n;
    trouble = problem;
    emit stateChanged();
}
void TimecodeService::setSettings(const TimecodeSettings &v)
{
    if (v == s) return;
    auto old = std::exchange(s, v);
    old.isFollowed = v.isFollowed;
    emit settingsChanged();
    if (old != s && isOn()) { stop(); start(); }
}
void TimecodeService::start()
{
    stop();
    set(State::Waiting);
    switch (s.source) {
    case TimecodeSettings::Source::Midi: break;
    case TimecodeSettings::Source::File: openFile(); break;
    case TimecodeSettings::Source::Input:
        // The only place that asks, and only because the user pressed Start.
        AudioInput::askPermission(this, [this, mine = turn](bool ok) {
            if (mine != turn || !isOn()) return;
            if (ok) listen();
#ifdef Q_OS_WIN
            else set(State::Problem, QStringLiteral("Audio input is not allowed. Turn it on for desktop apps in Windows Settings, Privacy, Microphone."));
#else
            else set(State::Problem, QStringLiteral("Audio input is not allowed. Turn it on for Amvon in System Settings, Privacy & Security, Microphone."));
#endif
        });
        break;
    }
}
void TimecodeService::stop()
{
    ++turn;
    patience.stop();
    reading.stop();
    input.reset();
    if (file) { file->disconnect(this); file->stop(); file.release()->deleteLater(); } // `stop` may be called from one of its signals
    ltc.reset();
    mtc = {};
    if (part != 0) { part = 0; emit progressChanged(); }
    if (code) { code.reset(); emit currentChanged(); if (followed) followed({}); }
    live->setTimecode({});
    set(State::Off);
}
void TimecodeService::listen()
{
    input = std::make_unique<AudioInput>(this, s.device.value_or(QString()), s.channel, s.rate, [this](const Timecode &t) { show(t); }, [this](const QString &name) {
        set(State::Problem, name.isEmpty() ? QStringLiteral("The chosen input is not connected.")
#ifdef Q_OS_WIN
            : QStringLiteral("“%1” could not be opened. Check that Windows Settings, Privacy, Microphone lets desktop apps listen.").arg(name)
#else
            : QStringLiteral("“%1” could not be opened.").arg(name)
#endif
        );
    });
}
void TimecodeService::midi(const MidiMessage &m)
{
    if (!isOn() || s.source != TimecodeSettings::Source::Midi) return;
    if (const auto t = mtc.read(m)) show(t->timecode);
}
void TimecodeService::lost()
{
    if (now != State::Locked) return;
    set(State::Waiting);
    live->setTimecode({});
    code.reset();
    emit currentChanged();
    if (followed) followed({});
}

// MARK: A file, read as fast as it would play, without making a sound

void TimecodeService::openFile()
{
    if (!s.file) { set(State::Problem, QStringLiteral("Choose a file with timecode.")); return; }
    const auto bad = [this] { reading.stop(); set(State::Problem, QStringLiteral("This file cannot be read as audio.")); };
    if (!QFileInfo(*s.file).isFile()) { bad(); return; }
    file = std::make_unique<QAudioDecoder>();
    fileRead = 0;
    fileStart = 0;
    fileEnded = false;
    connect(file.get(), &QAudioDecoder::bufferReady, this, [this] {
        if (fileStart == 0) { fileStart = steadySeconds(); reading.start(); }
        readFile();
    });
    connect(file.get(), &QAudioDecoder::finished, this, [this, bad] { if (fileStart == 0) bad(); else fileEnded = true; });
    connect(file.get(), qOverload<QAudioDecoder::Error>(&QAudioDecoder::error), this, [this, bad] { if (fileStart == 0) bad(); else fileEnded = true; });
    file->setSource(QUrl::fromLocalFile(*s.file));
    file->start();
}
void TimecodeService::readFile()
{
    if (!file) return;
    const double wanted = steadySeconds() - fileStart;
    std::optional<Timecode> last;
    QList<float> samples;
    while (fileRead < wanted && file->bufferAvailable()) {
        const auto b = file->read();
        const auto f = b.format();
        if (!b.isValid() || f.sampleRate() <= 0) break;
        if (!ltc) ltc.emplace(f.sampleRate(), s.rate);
        const int step = f.bytesPerFrame(), at = std::min(s.channel, f.channelCount() - 1) * f.bytesPerSample();
        const char *p = b.constData<char>();
        samples.resize(b.frameCount());
        for (qsizetype i = 0; i < samples.size(); ++i) samples[i] = f.normalizedSampleValue(p + i * step + at);
        const auto found = ltc->read(samples);
        if (!found.isEmpty()) last = Timecode::fromCount(found.last().timecode.count() + 1, found.last().timecode.rate);
        fileRead += double(samples.size()) / f.sampleRate();
    }
    const auto mine = turn;
    if (last) show(*last);
    if (mine != turn || !file) return; // what follows the time may have stopped this
    const double length = double(file->duration()) / 1000, p = length > 0 ? std::min(1.0, fileRead / length) : 0;
    if (p != part) { part = p; emit progressChanged(); }
    if (fileEnded && !file->bufferAvailable() && wanted >= fileRead) stop();
}

void TimecodeService::show(const Timecode &t)
{
    code = t;
    patience.start();
    set(State::Locked);
    emit currentChanged();
    // Every output and window watches the time, so it gets ten updates a second instead of thirty.
    if (const double at = steadySeconds(); at - lastShown >= 0.095) { lastShown = at; live->setTimecode(t.text()); }
    if (followed) followed(t.time());
}

} // namespace amvon
