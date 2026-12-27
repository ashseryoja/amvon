#pragma once
#include "Feed.h"
#include "Sound.h"
#include <QCameraDevice>
#include <QCameraFormat>
#include <QMediaDevices>

namespace amvon {

/// Cameras, microphones and capture cards this computer can see.
class CaptureDevices : public QObject {
    Q_OBJECT
public:
    struct Device { QString id, name; bool operator==(const Device &) const = default; };
    CaptureDevices();
    QList<Device> video() const;
    QList<Device> audio() const;
    /// The camera of an input: by its identifier, otherwise by its name. A capture card gets another identifier when it is plugged in elsewhere.
    static std::optional<QCameraDevice> camera(const MediaItem &i);
    bool isConnected(const MediaItem &i) const;
signals:
    void changed();
private:
    QMediaDevices watch;
};

/// A running input whose picture every output shares.
class InputSession : public QObject {
    Q_OBJECT
public:
    enum class Phase { Starting, Running, Failed };
    static inline const QString patternID = QStringLiteral("amvon.test-pattern");
    /// The browser brings its own pictures.
    static inline const QString browserPath = QStringLiteral("amvon.browser");
    InputSession(const MediaItem &i, Mixer *m);
    ~InputSession() override { stop(); }
    const std::shared_ptr<SurfaceFeed> feed;
    const MediaItem &item() const { return item_; }
    Phase phase() const { return phase_; }
    const QString &problem() const { return problem_; }
    void start();
    void stop();
    void update(const MediaItem &i);
    void setLevel(double l);
    void setDevice(const QByteArray &d);
    /// The largest picture up to full HD that still moves smoothly.
    static QCameraFormat best(const QList<QCameraFormat> &all);
signals:
    void phaseChanged();
private:
    class Capture;
    class Pattern;
    void set(Phase p, const QString &problem = {}) { if (p == phase_ && problem == problem_) return; phase_ = p; problem_ = problem; emit phaseChanged(); }
    void open();
    void close();
    void connectSound();
    MediaItem item_;
    Mixer *mixer;
    Phase phase_ = Phase::Starting;
    QString problem_;
    QThread *thread = nullptr;
    QObject *worker = nullptr;
    std::shared_ptr<SoundStream> stream;
    std::shared_ptr<Voice> voice;
    double level = 1;
    QByteArray device;
    bool isStopped = false, isLost = false;
    int turn = 0;
    QMediaDevices watch;
};

/// What Windows allows. Elsewhere everything is.
namespace privacy {
bool denies(const QString &what);   ///< "webcam", "microphone"
}

} // namespace amvon
