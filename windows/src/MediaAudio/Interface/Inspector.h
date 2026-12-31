#pragma once
#include "Core/RowList.h"
#include "Parts.h"

namespace amvon::mediaui {

/// The media inspector: one item of a bin, with a silent player of its own.
class Inspector : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QString key READ key NOTIFY itemChanged)
    /// image, video, audio, input. Empty: nothing is chosen.
    Q_PROPERTY(QString kind READ kind NOTIFY itemChanged)
    Q_PROPERTY(QString file READ file NOTIFY itemChanged)
    Q_PROPERTY(bool isMissing READ isMissing NOTIFY itemChanged)
    Q_PROPERTY(QObject *fields READ fields CONSTANT)
    Q_PROPERTY(amvon::RowList *markers READ markers CONSTANT)
    /// What can become of the item at its end: [{value, title}], values of the field `end`.
    Q_PROPERTY(QVariantList ends READ ends NOTIFY itemChanged)
    /// The name of the colour preset in use, or what its menu is called.
    Q_PROPERTY(QString preset READ preset NOTIFY itemChanged)
    Q_PROPERTY(bool isPlain READ isPlain NOTIFY itemChanged)
    Q_PROPERTY(QVariantList microphones READ microphones NOTIFY microphonesChanged)
    Q_PROPERTY(qreal position READ position NOTIFY positionChanged)
    Q_PROPERTY(bool isPlaying READ isPlaying NOTIFY playerChanged)
    Q_PROPERTY(qreal length READ length NOTIFY playerChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY playerChanged)
public:
    explicit Inspector(MediaEngine *e);
    QString key() const { return now ? text(now->id) : QString(); }
    QString kind() const { return now ? json::name(now->kind) : QString(); }
    QString file() const;
    bool isMissing() const { return now && engine->catalog.isMissing(*now); }
    QObject *fields() { return &map; }
    RowList *markers() { return &markerRows; }
    QVariantList ends() const;
    QString preset() const;
    bool isPlain() const { return !now || now->settings().effects == MediaEffects(); }
    QVariantList microphones() const;
    double position() const { return place; }
    bool isPlaying() const { return player && player->phase() == MediaPlayback::Phase::Playing; }
    double length() const;
    QString problem() const { return player && player->phase() == MediaPlayback::Phase::Failed ? player->problem() : QString(); }

    /// The page is open, or closed: only then something is loaded for it.
    Q_INVOKABLE void open(QQuickItem *view);
    Q_INVOKABLE void close();
    /// Turns an input on for this page.
    Q_INVOKABLE void openInput();
    Q_INVOKABLE void toggle();
    Q_INVOKABLE void seek(double t);
    Q_INVOKABLE void startHere();
    Q_INVOKABLE void endHere();
    Q_INVOKABLE void reveal() const;
    Q_INVOKABLE void locate() { if (now) engine->locate(now->id); }
    Q_INVOKABLE void addMarker();
    Q_INVOKABLE void removeMarker(const QString &id);
    Q_INVOKABLE void setMarkerTime(const QString &id, double t);
    Q_INVOKABLE void setMarkerName(const QString &id, const QString &name);
    void setMarkerCommand(const QUuid &id, const std::optional<Command> &c);
    Q_INVOKABLE void resetColour() { change([](MediaItem &i) { i.editSettings([](auto &s) { s.effects = {}; }); }); }
    MenuRows presetMenu();
signals:
    void itemChanged();
    void positionChanged();
    void playerChanged();
    void microphonesChanged();
private:
    void change(const std::function<void(MediaItem &)> &f) { if (now) engine->library.change({now->id}, f); }
    void changeMarkers(const QString &name, const std::function<void(QList<MediaMarker> &)> &f);
    void look();
    void sync();
    void load();
    void unload();
    void define();
    MediaEngine *engine;
    std::optional<MediaItem> now;
    LiveMap map;
    RowList markerRows;
    std::shared_ptr<MediaPlayback> player;
    QUuid held;
    QPointer<FeedView> view;
    bool isOpen = false;
    double place = 0;
    QTimer clock;
};

} // namespace amvon::mediaui
