#pragma once
#include "Automation/Commands/RemoteActions.h"
#include "Catalog.h"
#include "Server.h"
#include <QCache>
#include <QMutex>
#include <QTimer>

namespace amvon {

/// Small slide pictures over their background media, drawn on threads of their own. Safe on every thread.
class WebThumbnails {
public:
    WebThumbnails();
    ~WebThumbnails();
    /// The same after a restart, another as soon as the slide or its media changes.
    static QString version(const ProCue &cue, const ProSlide &slide);
    /// `done` gets nothing when it could not be drawn. It may run on another thread.
    void jpeg(const ProSlide &slide, const std::optional<MediaItem> &background, int width, const QHash<QUrl, QString> &files, const QString &key, std::function<void(const QByteArray &)> done);
private:
    static QByteArray draw(const ProSlide &slide, const std::optional<MediaItem> &background, int width, const QHash<QUrl, QString> &files);
    QThreadPool pool;
    QMutex lock;
    QCache<QString, QByteArray> kept{48 << 10}; ///< in KB
};

/// Answers requests that passed the server's checks and publishes live state. The format is described in docs/API.md. Belongs to the main thread.
class RemoteApi : public QObject {
    Q_OBJECT
public:
    explicit RemoteApi(AppContext *c, QObject *parent = nullptr);
    Catalog catalog;
    RemoteActions actions;
    std::function<void(const QByteArray &topic, const QByteArray &data)> publish;
    /// Nothing is computed for sockets while there are none.
    bool isWatched() const { return watched; }
    void setWatched(bool v);
    void handle(const HttpRequest &r, const PairedDevice &device, NetworkServer::Answer done);
    /// One WebSocket message: the same object as for `POST /api/v1/command`, with an optional `request` that comes back in the reply.
    QByteArray handleSocket(const QByteArray &text, const PairedDevice &device);
    /// The words of a slide from top to bottom.
    static QString text(const ProSlide &s);
    QJsonObject live();
    QJsonObject clock() const;
private:
    HttpResponse answer(const HttpRequest &r, const PairedDevice &device);
    void thumbnail(PresentationDocument *d, const QString &cue, const HttpRequest &r, NetworkServer::Answer done);
    QJsonObject playlist(const Playlist &p);
    QJsonObject presentation(PresentationDocument *d, const QString &id) const;
    QJsonObject controls() const;
    void refresh();
    void schedule();
    void send(const char *topic, const QJsonObject &value);
    AppContext *context;
    WebThumbnails thumbnails;
    QTimer soon, moving;
    QHash<QByteArray, QByteArray> last;
    int revision = 0;
    bool watched = false;
};

} // namespace amvon
