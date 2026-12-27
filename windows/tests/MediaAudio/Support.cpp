#include "Support.h"
#include <QAudioBufferInput>
#include <QDir>
#include <QMediaCaptureSession>
#include <QMediaFormat>
#include <QMediaRecorder>
#include <QPainter>
#include <QVideoFrame>
#include <QVideoFrameInput>

namespace amvon::tests {

void make::sound(const QString &path, double seconds, const std::function<double(double)> &f, int channels, int rate)
{
    const int n = int(std::lrint(seconds * rate));
    QByteArray d;
    const auto u32 = [&](quint32 v) { for (int i = 0; i < 4; ++i) d.append(char(v >> (8 * i))); };
    const auto u16 = [&](quint16 v) { d.append(char(v)); d.append(char(v >> 8)); };
    d.append("RIFF"); u32(quint32(36 + n * channels * 2)); d.append("WAVEfmt "); u32(16); u16(1); u16(quint16(channels)); u32(quint32(rate)); u32(quint32(rate * channels * 2)); u16(quint16(channels * 2)); u16(16);
    d.append("data"); u32(quint32(n * channels * 2));
    for (int i = 0; i < n; ++i) { const auto v = qint16(std::lrint(std::clamp(f(double(i) / rate), -1.0, 1.0) * 32767)); for (int c = 0; c < channels; ++c) u16(quint16(v)); }
    QDir().mkpath(QFileInfo(path).path());
    QFile file(path);
    if (file.open(QIODevice::WriteOnly)) file.write(d);
}
void make::picture(const QString &path, const QColor &c, const QSize &size)
{
    QDir().mkpath(QFileInfo(path).path());
    QImage i(size, c.alpha() < 255 ? QImage::Format_ARGB32 : QImage::Format_RGB32);
    i.fill(c);
    i.save(path);
}
bool make::clip(const QString &path, double seconds, const std::function<QColor(double)> &picture, const std::function<double(double)> &s, const QSize &size, int rate)
{
    QDir().mkpath(QFileInfo(path).path());
    QMediaCaptureSession session;
    QMediaRecorder recorder;
    QVideoFrameInput frames;
    QAudioFormat af;
    af.setSampleRate(48000); af.setChannelCount(2); af.setSampleFormat(QAudioFormat::Float);
    QAudioBufferInput buffers(af);
    session.setRecorder(&recorder);
    session.setVideoFrameInput(&frames);
    if (s) session.setAudioBufferInput(&buffers);
    QMediaFormat f(QMediaFormat::MPEG4);
    f.setVideoCodec(QMediaFormat::VideoCodec::H264);
    f.setAudioCodec(QMediaFormat::AudioCodec::AAC);
    recorder.setMediaFormat(f); recorder.setVideoResolution(size); recorder.setVideoFrameRate(rate);
    recorder.setEncodingMode(QMediaRecorder::AverageBitRateEncoding); recorder.setVideoBitRate(4'000'000); recorder.setAudioBitRate(192000);
    recorder.setOutputLocation(QUrl::fromLocalFile(path));
    recorder.setAutoStop(true);
    const int all = int(std::lrint(seconds * rate)), sounds = s ? int(std::ceil(seconds * 48000 / 1024)) : 0;
    int v = 0, a = 0;
    const auto giveFrames = [&] {
        while (v <= all) {
            if (v == all) { if (!frames.sendVideoFrame({})) return; ++v; return; }
            QImage i(size, QImage::Format_RGB32);
            i.fill(picture(double(v) / rate));
            QVideoFrame x(i);
            x.setStartTime(qint64(v) * 1000000 / rate); x.setEndTime(qint64(v + 1) * 1000000 / rate);
            if (!frames.sendVideoFrame(x)) return;
            ++v;
        }
    };
    const auto giveSound = [&] {
        while (s && a <= sounds) {
            if (a == sounds) { if (!buffers.sendAudioBuffer({})) return; ++a; return; }
            const int n = std::min(1024, int(std::lrint(seconds * 48000)) - a * 1024);
            if (n > 0) {
                QByteArray d(n * 8, 0);
                auto *p = reinterpret_cast<float *>(d.data());
                for (int i = 0; i < n; ++i) p[i * 2] = p[i * 2 + 1] = float(s(double(a * 1024 + i) / 48000));
                if (!buffers.sendAudioBuffer(QAudioBuffer(d, af, qint64(a) * 1024 * 1000000 / 48000))) return;
            }
            ++a;
        }
    };
    QObject::connect(&frames, &QVideoFrameInput::readyToSendVideoFrame, &frames, giveFrames);
    QObject::connect(&buffers, &QAudioBufferInput::readyToSendAudioBuffer, &buffers, giveSound);
    recorder.record();
    const bool ok = soon([&] { return recorder.recorderState() == QMediaRecorder::StoppedState; }, 30) && recorder.error() == QMediaRecorder::NoError;
    if (!ok) qWarning() << "no clip:" << recorder.errorString();
    return ok;
}

} // namespace amvon::tests
