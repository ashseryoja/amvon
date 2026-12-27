#pragma once
#include "MediaAudio/Engine/Sound.h"
#include "Tests.h"
#include <QColor>
#include <QCoreApplication>
#include <QImage>
#include <cmath>

namespace amvon::tests {

/// Runs the event loop until `ok`, or until time is up.
template<class F> bool soon(F ok, double seconds = 8)
{
    const double end = hostNow() + seconds;
    while (!ok()) { if (hostNow() > end) return false; QTest::qWait(5); }
    return true;
}
inline void pause(double seconds) { QTest::qWait(int(seconds * 1000)); }

namespace make {
/// A sound file; `f` gives the value for a time.
void sound(const QString &path, double seconds, const std::function<double(double)> &f, int channels = 2, int rate = 48000);
inline void tone(const QString &path, double seconds, double hertz = 440, double loud = 0.5) { sound(path, seconds, [=](double t) { return loud * std::sin(t * hertz * 2 * M_PI); }); }
void picture(const QString &path, const QColor &c, const QSize &size = {64, 36});
/// A video of one colour at a time, with sound if `s` is given.
bool clip(const QString &path, double seconds, const std::function<QColor(double)> &picture, const std::function<double(double)> &s = {}, const QSize &size = {320, 180}, int rate = 30);
}

/// Writes down what the mixer makes.
class Ear {
public:
    explicit Ear(Mixer &m) { held = m.listen([this](const float *s, int n) { std::lock_guard l(lock); all.insert(all.end(), s, s + n * 2); }); }
    ~Ear() { held.reset(); QTest::qWait(12); }
    std::vector<float> left() const { std::lock_guard l(lock); std::vector<float> r(all.size() / 2); for (size_t i = 0; i < r.size(); ++i) r[i] = all[i * 2]; return r; }
    int frames() const { std::lock_guard l(lock); return int(all.size() / 2); }
private:
    mutable std::mutex lock;
    std::vector<float> all;
    std::shared_ptr<void> held;
};
/// The largest step from one sample to the next: a click is a step no wave makes by itself.
inline float jump(const std::vector<float> &s, size_t from = 1, size_t to = SIZE_MAX) { float r = 0; for (size_t i = std::max<size_t>(1, from); i < std::min(to, s.size()); ++i) r = std::max(r, std::abs(s[i] - s[i - 1])); return r; }
inline double loudness(const std::vector<float> &s, size_t from, size_t n) { double r = 0; size_t k = 0; for (size_t i = from; i < std::min(from + n, s.size()); ++i, ++k) r += double(s[i]) * s[i]; return k ? std::sqrt(r / double(k)) : 0; }
/// Where sound begins, or the end.
inline size_t begin(const std::vector<float> &s, float over = 0.001f) { for (size_t i = 0; i < s.size(); ++i) if (std::abs(s[i]) > over) return i; return s.size(); }

} // namespace amvon::tests
