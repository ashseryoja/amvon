#pragma once
#include "MediaAudio/Library/Settings.h"
#include "Core/Feature.h"
#include <QDateTime>
#include <QTimer>
#include <functional>

class QVideoFrame;

namespace amvon {

class FilmCanvas;

/// Encodes pictures and sound and writes the file, on a thread of its own: neither a slow disk nor a slow encoder holds up the show.
class MovieWriter : public QObject {
    Q_OBJECT
public:
    struct Plan { QString file; QSize size; RecordingSettings settings; };
    explicit MovieWriter(const Plan &p);
    /// Creates the file. `ready` or `failed` tells how it went.
    void open();
    ~MovieWriter() override;
    /// Pictures and sound may come as soon as `ready` was sent. False: it cannot take more just now. From one thread at a time.
    bool give(const QVideoFrame &f);
    bool give(const float *stereo, int frames, qint64 at);
    /// Nothing may be given any more. `finished` comes once the file is complete.
    void finish();
    /// What can be written on this computer. The first look takes a moment: not on the main thread.
    static bool can(RecordingSettings::Codec c);
signals:
    void ready();
    void failed(const QString &why);
    void finished();
private:
    struct Private;
    std::unique_ptr<Private> d;
};

/// Records one audience screen as a file: its own copy of the output is drawn off screen, so windows and cables do not matter.
class Recorder : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    /// idle, recording, finishing
    Q_PROPERTY(QString phase READ phaseName NOTIFY phaseChanged)
    Q_PROPERTY(bool isRecording READ isRecording NOTIFY phaseChanged)
    Q_PROPERTY(qreal elapsed READ elapsed NOTIFY elapsedChanged)
    Q_PROPERTY(int dropped READ dropped NOTIFY droppedChanged)
    /// Bytes, or less than zero when nobody knows.
    Q_PROPERTY(qreal freeBytes READ freeBytes NOTIFY spaceChanged)
    Q_PROPERTY(bool lowSpace READ lowSpace NOTIFY spaceChanged)
    Q_PROPERTY(QString file READ file NOTIFY phaseChanged)
    Q_PROPERTY(QString screenName READ screenName NOTIFY phaseChanged)
public:
    enum class Phase { Idle, Recording, Finishing };
    Recorder(AppContext *c, SoundSource *s);
    ~Recorder() override;
    static constexpr qint64 warnBytes = 5LL << 30, stopBytes = 500LL << 20;

    /// Says what is wrong when it cannot start.
    std::optional<QString> start(const RecordingSettings &s);
    void stop();
    /// The program ends: the file is completed, and this waits for it.
    void finishNow();
    Phase phase() const { return now; }
    QString phaseName() const { return now == Phase::Idle ? QStringLiteral("idle") : now == Phase::Recording ? QStringLiteral("recording") : QStringLiteral("finishing"); }
    bool isRecording() const { return now == Phase::Recording; }
    double elapsed() const { return time; }
    int dropped() const { return lost; }
    double freeBytes() const { return double(space); }
    bool lowSpace() const { return isLow; }
    const QString &file() const { return path; }
    const QString &screenName() const { return name; }
    /// What went wrong while it was recording.
    std::function<void(const QString &)> onError;
    /// The file is complete.
    std::function<void(const QString &)> onSaved;

    static qint64 freeAt(const QString &path);
    static QString newFile(const QString &folder, const QString &ending, const QDateTime &now = QDateTime::currentDateTime());
signals:
    void phaseChanged();
    void elapsedChanged();
    void droppedChanged();
    void spaceChanged();
private:
    struct Sound;
    struct Pending;
    void begin();
    void look();
    void checkSpace();
    void close();
    void failed(const QString &why);
    void setPhase(Phase p);
    AppContext *context;
    SoundSource *source;
    std::unique_ptr<FilmCanvas> canvas;
    std::unique_ptr<MovieWriter> writer;
    std::shared_ptr<Sound> sound;
    std::shared_ptr<Pending> pending;
    QTimer clock;
    Phase now = Phase::Idle;
    bool isDrawn = false, isOpen = false, isLow = false;
    int waits = 0, lost = 0, looks = 0;
    double from = -1, until = 0, time = 0, bits = 0;
    qint64 space = -1;
    QString path, name, trouble;
};

} // namespace amvon
