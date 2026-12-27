#pragma once
#include "Playback.h"

namespace amvon {

/// What the transport shows for one layer. The running time has a signal of its own: it changes ten times a second, and nothing around it is laid out again.
class TransportLane : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QString layer READ layerName CONSTANT)
    Q_PROPERTY(bool isShown READ isShown NOTIFY itemChanged)
    /// The identifier of the item, empty when nothing is there.
    Q_PROPERTY(QString key READ key NOTIFY itemChanged)
    Q_PROPERTY(QString name READ name NOTIFY itemChanged)
    Q_PROPERTY(QString kind READ kind NOTIFY itemChanged)
    Q_PROPERTY(QString mode READ mode NOTIFY itemChanged)
    Q_PROPERTY(QList<qreal> markers READ markers NOTIFY itemChanged)
    Q_PROPERTY(QStringList markerNames READ markerNames NOTIFY itemChanged)
    Q_PROPERTY(qreal from READ from NOTIFY itemChanged)
    Q_PROPERTY(bool hasLength READ hasLength NOTIFY stateChanged)
    Q_PROPERTY(qreal length READ length NOTIFY stateChanged)
    Q_PROPERTY(qreal end READ endsAt NOTIFY stateChanged)
    Q_PROPERTY(bool isPlaying READ isPlaying NOTIFY stateChanged)
    Q_PROPERTY(bool isPaused READ isPaused NOTIFY stateChanged)
    /// Why it cannot be played, empty when it can.
    Q_PROPERTY(QString problem READ problem NOTIFY stateChanged)
    /// Name of what comes back when this item is over.
    Q_PROPERTY(QString back READ back NOTIFY stateChanged)
    Q_PROPERTY(qreal position READ position NOTIFY positionChanged)
    Q_PROPERTY(qreal remaining READ left NOTIFY positionChanged)
    /// What the button for the next marker says, empty when there is none.
    Q_PROPERTY(QString nextMarkerName READ nextMarkerName NOTIFY markerChanged)
public:
    struct State {
        std::optional<MediaItem> item;
        std::optional<double> duration;
        double end = 0, position = 0;
        MediaPlayback::Phase phase = MediaPlayback::Phase::Paused;
        QString problem, back;
    };
    explicit TransportLane(OutputLayer l) : layer(l) {}
    void set(const State &s);
    const State &state() const { return now; }
    const OutputLayer layer;
    const std::optional<MediaItem> &item() const { return now.item; }
    std::optional<double> remaining() const { return now.duration ? std::optional(std::max(0.0, now.end - now.position)) : std::nullopt; }
    std::optional<MediaMarker> nextMarker() const;

    QString layerName() const { return json::name(layer); }
    bool isShown() const { return now.item.has_value(); }
    QString key() const { return now.item ? text(now.item->id) : QString(); }
    QString name() const { return now.item ? now.item->name : QString(); }
    QString kind() const { return now.item ? json::name(now.item->kind) : QString(); }
    QString mode() const { return now.item ? json::name(now.item->playback) : QString(); }
    QList<qreal> markers() const;
    QStringList markerNames() const { QStringList r; if (now.item) for (const auto &m : now.item->settings().markers) r.append(m.name); return r; }
    double from() const { return now.item ? now.item->inPoint : 0; }
    bool hasLength() const { return now.duration.has_value(); }
    double length() const { return now.duration.value_or(0); }
    double endsAt() const { return now.end; }
    bool isPlaying() const { return now.phase == MediaPlayback::Phase::Playing || now.phase == MediaPlayback::Phase::Loading; }
    bool isPaused() const { return now.phase == MediaPlayback::Phase::Paused; }
    QString problem() const { return now.problem; }
    QString back() const { return now.back; }
    double position() const { return now.position; }
    double left() const { return remaining().value_or(0); }
    QString nextMarkerName() const { return marker; }
signals:
    void itemChanged();
    void stateChanged();
    void positionChanged();
    void markerChanged();
private:
    State now;
    QString marker;
};

/// Times as the transport writes them.
namespace times {
/// Time that is left: a second counts until it is over.
QString left(std::optional<double> seconds);
/// Time that has passed: a second counts once it is over.
QString passed(double seconds);
/// With hundredths, as in the fields of the inspector.
QString exact(double seconds);
/// "1:02:03.5", "2:03", "45,5". Nothing for anything else.
std::optional<double> read(const QString &typed);
}

} // namespace amvon
