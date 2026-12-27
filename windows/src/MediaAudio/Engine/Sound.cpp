#include "Sound.h"
#include <QAudioDecoder>
#include <QAudioSink>
#include <QMediaDevices>
#include <QThread>
#include <QUrl>
#include <cmath>
#include <numbers>

namespace amvon {

double hostNow() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
double sound::loudness(double level) { return level <= 0 ? 0 : level >= 1 ? 1 : std::sin(level * std::numbers::pi / 2); }

// MARK: A whole file

namespace {
std::atomic<int> readers = 0;
std::atomic<bool> noMoreReading = false;
QAudioFormat floats(int channels)
{
    QAudioFormat f;
    f.setSampleRate(sound::rate); f.setChannelCount(channels); f.setSampleFormat(QAudioFormat::Float);
    return f;
}
}

/// Reads one file on a thread of its own. It gives up when nobody holds the clip any more.
class SoundClip::Reader : public QObject {
public:
    Reader(std::weak_ptr<SoundClip> c, const QString &path) : clip(std::move(c)), path(path) {}
    void start()
    {
        // The first look tells how many channels there are: a file with one has to be as loud on both sides.
        decoder = std::make_unique<QAudioDecoder>();
        connectTo([this] {
            const auto b = decoder->read();
            const int n = b.format().channelCount();
            QMetaObject::invokeMethod(this, [this, n] { read(n == 1 ? 1 : 2); }, Qt::QueuedConnection);
        });
        decoder->setSource(QUrl::fromLocalFile(path));
        decoder->start();
    }
private:
    void connectTo(std::function<void()> onBuffer)
    {
        auto *d = decoder.get();
        connect(d, &QAudioDecoder::durationChanged, this, [this](qint64 ms) {
            const auto c = clip.lock();
            if (!c || ms <= 0) return;
            c->length_ = ms * sound::rate / 1000;
            if (double(ms) / 1000 > longest) { c->state_ = State::TooLong; end(); }
        });
        connect(d, &QAudioDecoder::bufferReady, this, [this, onBuffer = std::move(onBuffer)] { if (!isOver) onBuffer(); });
        connect(d, &QAudioDecoder::finished, this, [this] { finish(); });
        connect(d, qOverload<QAudioDecoder::Error>(&QAudioDecoder::error), this, [this] { fail(); });
    }
    void read(int channels)
    {
        if (isOver) return;
        // A decoder cannot begin again with another format.
        QObject::disconnect(decoder.get(), nullptr, this, nullptr);
        decoder = std::make_unique<QAudioDecoder>();
        isReading = true;
        decoder->setAudioFormat(floats(channels));
        connectTo([this, channels] {
            const auto b = decoder->read();
            const auto c = clip.lock();
            if (!c || noMoreReading) { end(); return; }
            if (channels == 2) c->append(b.constData<float>(), int(b.frameCount()));
            else {
                both.resize(size_t(b.frameCount()) * 2);
                const float *s = b.constData<float>();
                for (qsizetype i = 0; i < b.frameCount(); ++i) both[size_t(i) * 2] = both[size_t(i) * 2 + 1] = s[i];
                c->append(both.data(), int(b.frameCount()));
            }
            if (c->ready() >= qint64(longest + 60) * sound::rate) { c->state_ = State::TooLong; end(); return; }
            c->state_ = State::Reading;
        });
        decoder->setSource(QUrl::fromLocalFile(path));
        decoder->start();
    }
    void finish()
    {
        if (isOver) return;
        const auto c = clip.lock();
        if (c && !isReading) { fail(); return; }
        if (c) c->state_.store(c->ready() > 0 ? State::Ready : State::Failed, std::memory_order_release);
        end();
    }
    void fail()
    {
        if (isOver) return;
        // Damaged near its end: what could be read is played.
        if (const auto c = clip.lock()) c->state_.store(c->ready() > sound::rate / 2 ? State::Ready : State::Failed, std::memory_order_release);
        end();
    }
    void end()
    {
        if (isOver) return;
        isOver = true;
        QMetaObject::invokeMethod(this, [this] { decoder.reset(); deleteLater(); thread()->quit(); }, Qt::QueuedConnection);
    }
    std::weak_ptr<SoundClip> clip;
    const QString path;
    std::unique_ptr<QAudioDecoder> decoder;
    std::vector<float> both;
    bool isReading = false, isOver = false;
};

std::shared_ptr<SoundClip> SoundClip::open(const QString &path)
{
    std::shared_ptr<SoundClip> c(new SoundClip);
    c->parts = std::make_unique<std::unique_ptr<qint16[]>[]>(size_t(longest) + 64);
    auto *t = new QThread;
    auto *r = new Reader(c, path);
    r->moveToThread(t);
    ++readers;
    QObject::connect(t, &QThread::started, r, [r] { r->start(); });
    // The thread counts as gone before its object is: nobody has to wait for an event loop.
    QObject::connect(t, &QThread::finished, t, [] { --readers; }, Qt::DirectConnection);
    QObject::connect(t, &QThread::finished, t, &QObject::deleteLater);
    t->setObjectName(QStringLiteral("Amvon reads sound"));
    t->start();
    return c;
}
void SoundClip::stopReading()
{
    noMoreReading = true;
    for (int i = 0; i < 300 && readers > 0; ++i) QThread::msleep(10);
    noMoreReading = false;
}
void SoundClip::append(const float *s, int frames)
{
    qint64 n = ready_.load(std::memory_order_relaxed);
    for (int i = 0; i < frames;) {
        const size_t part = size_t(n / perPart);
        const int place = int(n % perPart), k = std::min(frames - i, perPart - place);
        if (part >= size_t(longest) + 64) break;
        if (!parts[part]) parts[part] = std::make_unique<qint16[]>(size_t(perPart) * 2);
        qint16 *to = parts[part].get() + place * 2;
        for (int j = 0; j < k * 2; ++j) to[j] = qint16(std::lrint(std::clamp(s[i * 2 + j] * scale, -32767.0f, 32767.0f)));
        n += k; i += k;
    }
    ready_.store(n, std::memory_order_release);
}
void SoundClip::add(qint64 at, int frames, float *out, float from, float to) const
{
    const qint64 end = ready();
    const float each = (to - from) / float(std::max(1, frames));
    int i = at < 0 ? int(std::min<qint64>(-at, frames)) : 0;
    while (i < frames && at + i < end) {
        const qint64 p = at + i;
        const int place = int(p % perPart), k = int(std::min<qint64>({frames - i, perPart - place, end - p}));
        const qint16 *s = parts[size_t(p / perPart)].get() + place * 2;
        for (int j = 0; j < k; ++j) {
            const float g = (from + each * float(i + j)) / scale;
            out[(i + j) * 2] += float(s[j * 2]) * g;
            out[(i + j) * 2 + 1] += float(s[j * 2 + 1]) * g;
        }
        i += k;
    }
}

// MARK: From one clock and rate to another

void Resampler::prepare(double deviceRate)
{
    step = double(sound::rate) / deviceRate;
    // Below 48 kHz the highest tones have to go first, or they would come back as other ones.
    const double cut = std::min(1.0, 1 / step) * 0.95;
    table.assign(size_t(phases + 1) * taps, 0);
    for (int p = 0; p <= phases; ++p) {
        double sum = 0;
        float *row = table.data() + p * taps;
        for (int i = 0; i < taps; ++i) {
            const double x = i - (taps / 2 - 1) - double(p) / phases, y = x * std::numbers::pi * cut, w = x / (taps / 2);
            const double window = std::abs(w) >= 1 ? 0 : 0.42 + 0.5 * std::cos(std::numbers::pi * w) + 0.08 * std::cos(2 * std::numbers::pi * w);
            const double v = (std::abs(y) < 1e-9 ? 1 : std::sin(y) / y) * window;
            row[i] = float(v); sum += v;
        }
        for (int i = 0; i < taps; ++i) row[i] = float(row[i] / sum);
    }
    reset();
}
void Resampler::reset() { input.assign(size_t(taps), 0); at = taps / 2 - 1; last[0] = last[1] = 0; }
void Resampler::feed(const float *s, int frames)
{
    // What lies behind is not needed any more.
    const int used = int(at) - (taps / 2 - 1);
    if (used > 4096) { input.erase(input.begin(), input.begin() + used * 2); at -= used; }
    input.insert(input.end(), s, s + frames * 2);
}
bool Resampler::make(float *out, int frames, double drift)
{
    const double by = step * (1 + drift);
    const int there = int(input.size() / 2);
    int i = 0;
    for (; i < frames; ++i, at += by) {
        const int n = int(at);
        if (n + taps / 2 >= there) break;
        const double f = (at - n) * phases;
        const int p = int(f);
        const float k = float(f - p), *a = table.data() + p * taps, *b = a + taps, *s = input.data() + (n - (taps / 2 - 1)) * 2;
        float l = 0, r = 0;
        for (int t = 0; t < taps; ++t) { const float c = a[t] + (b[t] - a[t]) * k; l += s[t * 2] * c; r += s[t * 2 + 1] * c; }
        out[i * 2] = last[0] = l; out[i * 2 + 1] = last[1] = r;
    }
    const bool whole = i == frames;
    // Nothing left: the last value sinks to silence instead of breaking off.
    for (; i < frames; ++i) { last[0] *= 0.97f; last[1] *= 0.97f; out[i * 2] = last[0]; out[i * 2 + 1] = last[1]; }
    return whole;
}

std::span<const float> SoundConverter::convert(const QAudioBuffer &b)
{
    const auto f = b.format();
    const int n = int(b.frameCount()), c = f.channelCount();
    if (!b.isValid() || n <= 0 || c <= 0) return {};
    stereo.resize(size_t(n) * 2);
    const auto take = [&](auto value) {
        for (int i = 0; i < n; ++i) {
            float l, r;
            if (c == 1) l = r = value(i);
            else if (c < 6) { l = value(i * c); r = value(i * c + 1); }
            else {
                // Surround sound: the middle and the back go to both sides, all of it a little lower so that nothing overshoots.
                const float mid = value(i * c + 2) * 0.707f;
                l = (value(i * c) + mid + value(i * c + 4) * 0.707f) * 0.5f;
                r = (value(i * c + 1) + mid + value(i * c + 5) * 0.707f) * 0.5f;
            }
            stereo[size_t(i) * 2] = l; stereo[size_t(i) * 2 + 1] = r;
        }
    };
    switch (f.sampleFormat()) {
    case QAudioFormat::Float: { const float *s = b.constData<float>(); take([s](int i) { return s[i]; }); break; }
    case QAudioFormat::Int16: { const qint16 *s = b.constData<qint16>(); take([s](int i) { return float(s[i]) / 32768.0f; }); break; }
    case QAudioFormat::Int32: { const qint32 *s = b.constData<qint32>(); take([s](int i) { return float(double(s[i]) / 2147483648.0); }); break; }
    case QAudioFormat::UInt8: { const quint8 *s = b.constData<quint8>(); take([s](int i) { return (float(s[i]) - 128.0f) / 128.0f; }); break; }
    default: return {};
    }
    if (f.sampleRate() == sound::rate) return stereo;
    if (!resampler || rate != f.sampleRate()) {
        rate = f.sampleRate();
        resampler = std::make_unique<Resampler>();
        // The resampler counts from 48 kHz to a device; here it is the other way round.
        resampler->prepare(double(sound::rate) * sound::rate / rate);
    }
    resampler->feed(stereo.data(), n);
    const int m = std::max(0, int((resampler->waiting() - 17) * sound::rate / rate));
    result.resize(size_t(m) * 2);
    if (m > 0) resampler->make(result.data(), m, 0);
    return result;
}
void SoundConverter::reset() { if (resampler) resampler->reset(); }

// MARK: Sound that arrives while it plays

void SoundStream::push(const float *s, int frames, double media)
{
    std::lock_guard l(m);
    if (isClosed || frames <= 0) return;
    if (isFresh) {
        // A player hands over whole pieces: what lies before the wanted place is left out.
        if (from >= 0 && media >= 0 && media < from) {
            const int skip = int(std::lrint((from - media) * sound::rate));
            if (skip >= frames) return;
            s += skip * 2; frames -= skip;
        }
        isFresh = false; owed = 0;
        startAt = hostNow() + hold;
    }
    // Something came too late and silence was heard in its place. The picture went on, so that much is left out here.
    if (owed > 0) { const int skip = std::min(owed, frames); owed -= skip; s += skip * 2; frames -= skip; if (frames <= 0) return; }
    if (count + frames > capacity) drop(count + frames - capacity);
    for (int i = 0; i < frames; ++i) {
        const size_t p = size_t((first + count + i) % capacity) * 2;
        ring[p] = s[i * 2]; ring[p + 1] = s[i * 2 + 1];
    }
    count += frames;
}
void SoundStream::drop(int n) { n = std::min(n, count); first = (first + n) % capacity; count -= n; }
void SoundStream::restart(double media) { std::lock_guard l(m); drop(count); from = media; isFresh = true; isClosed = false; startAt = -1; owed = 0; }
void SoundStream::close() { std::lock_guard l(m); isClosed = true; isFresh = true; startAt = -1; }
int SoundStream::pull(float *out, int frames, double now)
{
    std::lock_guard l(m);
    if (count == 0 && (isFresh || isClosed)) return 0;
    if (startAt >= 0) { if (now < startAt) return 0; startAt = -1; }
    const int n = std::min(frames, count);
    for (int i = 0; i < n; ++i) {
        const size_t p = size_t((first + i) % capacity) * 2;
        out[i * 2] = ring[p]; out[i * 2 + 1] = ring[p + 1];
    }
    drop(n);
    if (!isClosed && !isFresh && n < frames) owed = std::min(owed + frames - n, sound::rate / 2);
    return n;
}

// MARK: One thing that sounds

void Voice::fade(std::optional<double> f, double t, double seconds)
{
    std::lock_guard l(m);
    from = f ? *f : level_.load(); to = t; faded = 0;
    fadeLength = qint64(std::max(0.0, seconds) * sound::rate); fitsEnd = t <= 0;
    level_ = fadeLength > 0 ? from : to;
}
void Voice::run(bool on) { std::lock_guard l(m); running = on; }
void Voice::jump(qint64 frame, bool anew)
{
    std::lock_guard l(m);
    // The old place dies away under the new one.
    if (edge > 0) { tailAt = at; tailLeft = sound::block; tailFrom = 0; edge = 0; rest[0] = rest[1] = 0; }
    at = std::max<qint64>(0, frame); position_ = at; atEnd_ = false;
    if (anew) turns_ = rounds = 0;
}
void Voice::setPart(qint64 i, qint64 o, std::optional<int> t, qint64 lap)
{
    std::lock_guard l(m);
    in = i; out = std::max(o, i + 1); times = t; overlap = std::clamp<qint64>(lap, 0, (out - in) / 2);
    if (at < out) atEnd_ = false;
}
void Voice::finish() { std::lock_guard l(m); over = true; }

void Voice::clipInto(float *dest, int frames)
{
    std::fill_n(dest, size_t(frames) * 2, 0.0f);
    const qint64 length = clip->length();
    const bool isWhole = clip->state() == SoundClip::State::Ready;
    int i = 0;
    while (i < frames && !atEnd_) {
        const qint64 end = std::min(out, length > 0 ? length : out);
        if (at >= end) {
            if (hasNext()) {
                turns_ = ++rounds;
                // Cut out of the middle, the end does not fit the start by itself: it goes on for a moment under it.
                if (overlap == 0 && end < length) { tailAt = at; tailLeft = sound::block / 2; tailFrom = i; }
                at = in + overlap;
                continue;
            }
            atEnd_ = true;
            // A file that is cut short would break off.
            if (end < length) { tailAt = at; tailLeft = sound::block; tailFrom = i; }
            break;
        }
        const qint64 lap = overlap > 0 && hasNext() ? end - overlap : end;
        int n = int(std::min<qint64>(frames - i, (at < lap ? lap : end) - at));
        if (!isWhole) {
            const qint64 there = clip->ready() - at;
            if (there <= 0) break;   // still being read: it waits here
            n = int(std::min<qint64>(n, there));
        }
        if (at >= lap) {
            const double a = double(at - lap) / double(overlap), b = double(at - lap + n) / double(overlap);
            clip->add(at, n, dest + i * 2, float(sound::loudness(1 - a)), float(sound::loudness(1 - b)));
            clip->add(in + (at - lap), n, dest + i * 2, float(sound::loudness(a)), float(sound::loudness(b)));
        } else clip->add(at, n, dest + i * 2, 1, 1);
        at += n; i += n;
    }
    position_ = at;
}
bool Voice::render(float *mix, int frames, double now)
{
    std::lock_guard l(m);
    own.resize(size_t(frames) * 2);
    const bool sounds = running && !over;
    int got = frames;
    double begins = edge, ends = edge;
    if (sounds || edge > 0) {
        const qint64 before = at;
        if (clip) clipInto(own.data(), frames);
        else { got = stream->pull(own.data(), frames, now); std::fill(own.begin() + got * 2, own.end(), 0.0f); }
        const bool hasSound = clip ? at != before : got > 0;
        if (!hasSound) { ends = begins = 0; edge = 0; }
        // Starts within 3 ms, stops within 10.
        else if (sounds) { ends = std::min(1.0, edge + double(frames) / (0.003 * sound::rate)); }
        else ends = 0;
        // A stream that runs dry in the middle of a block sinks to silence there.
        if (!clip && got > 0 && got < frames) { const int n = std::min(got, 96); for (int i = 0; i < n; ++i) { const float g = float(i) / float(n); own[size_t(got - 1 - i) * 2] *= g; own[size_t(got - 1 - i) * 2 + 1] *= g; } ends = 0; }
    } else std::fill(own.begin(), own.end(), 0.0f);
    // The fade counts only while something is heard, so a file that opens slowly still comes in from silence.
    double a = level_, b = a;
    if (fadeLength > 0) {
        if (fitsEnd && clip && !hasNext()) {
            const qint64 left = std::min(out, clip->length()) - at + (sounds ? frames : 0);
            if (fadeLength - faded > std::max<qint64>(left, 1)) {
                // The rest of the way has to fit into the rest of the file.
                from = a; faded = 0; fadeLength = std::max<qint64>(left, frames);
            }
        }
        if (edge > 0 || ends > 0 || !running) faded = std::min(faded + frames, fadeLength);
        b = from + (to - from) * double(faded) / double(fadeLength);
        if (faded >= fadeLength) { fadeLength = 0; b = to; }
        level_ = b;
    }
    const double g = heard < 0 ? gain : heard;
    heard = gain;
    const double first = g * sound::loudness(a), last = gain * sound::loudness(b);
    const int ramp = std::max(1, int(std::ceil(std::abs(ends - begins) * (ends > begins ? 0.003 * sound::rate : frames))));
    for (int i = 0; i < frames; ++i) {
        const double e = i >= ramp ? ends : begins + (ends - begins) * i / ramp;
        const float v = float((first + (last - first) * i / frames) * e);
        mix[i * 2] += own[size_t(i) * 2] * v; mix[i * 2 + 1] += own[size_t(i) * 2 + 1] * v;
    }
    // Whatever broke off in the middle of a wave sinks to silence instead.
    if (begins <= 0 && (rest[0] != 0 || rest[1] != 0)) {
        for (int i = 0; i < std::min(frames, 240); ++i) { rest[0] *= 0.97f; rest[1] *= 0.97f; mix[i * 2] += rest[0]; mix[i * 2 + 1] += rest[1]; }
        rest[0] = rest[1] = 0;
    }
    if (ends > 0) { rest[0] = own[size_t(frames) * 2 - 2] * float(last * ends); rest[1] = own[size_t(frames) * 2 - 1] * float(last * ends); } else rest[0] = rest[1] = 0;
    if (tailLeft > 0 && clip) {
        const int n = std::min(tailLeft, frames - tailFrom);
        const float x = float(tailLeft) / sound::block, y = float(tailLeft - n) / sound::block;
        clip->add(tailAt, n, mix + tailFrom * 2, float(last) * x, float(last) * y);
        tailAt += n; tailLeft -= n; tailFrom = 0;
    }
    edge = ends;
    return !(over && edge <= 0 && tailLeft <= 0);
}

} // namespace amvon
