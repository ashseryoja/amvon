#pragma once
#include "Catalog.h"
#include "Settings.h"

namespace amvon {

/// Changes to the media and audio playlists of the workspace.
class MediaLibrary : public QObject {
    Q_OBJECT
public:
    MediaLibrary(AppContext *c, SettingsBox *s, MediaCatalog *catalog) : context(c), settings(s), catalog(catalog) {}

    const QList<MediaPlaylist> &all() const { return context->workspace()->media.items(); }
    /// Playlists of a bin. Those of the DJ panel are kept apart.
    QList<MediaPlaylist> playlists(bool audio) const;
    QList<MediaPlaylist> djPlaylists() const;
    QList<MediaItem> inputs() const;
    const MediaItem *item(const QUuid &id) const;
    const MediaPlaylist *playlist(const QUuid &id) const { return context->workspace()->media.find(id); }
    const MediaPlaylist *playlistOf(const QUuid &item) const;
    QList<MediaItem> everything() const;

    QUuid addPlaylist(const QString &name, bool audio, const std::optional<QString> &folder = {});
    template<class F> void changePlaylist(const QUuid &id, F f) { context->workspace()->media.editItem(id, f); }
    void removePlaylist(const QUuid &id);
    void movePlaylist(const QUuid &id, const QUuid &before);

    void change(const QSet<QUuid> &ids, const std::function<void(MediaItem &)> &f);
    void remove(const QSet<QUuid> &ids);
    /// Moves items, keeping their order, in front of `before` or to the end of the playlist.
    void move(const QSet<QUuid> &ids, const QUuid &playlist, const QUuid &before = {});
    void duplicate(const QSet<QUuid> &ids);
    /// The version kept in the bin: same item, otherwise same file. A slide or macro then needs only the path.
    MediaItem resolved(const MediaItem &m) const;

    /// The next item in the same playlist that can play, honouring shuffle and repeat. Nothing at the end.
    std::optional<MediaItem> next(const QUuid &after, int step = 1);
    QUuid addDJ(const QString &name, const DJRules &rules, bool shuffles = true, bool repeats = true, const QList<MediaItem> &items = {});
    /// The track a DJ playlist plays next. At random, every track comes once before any comes again, and none twice in a row. Nothing when a round is over and `wraps` is false.
    std::optional<MediaItem> pick(const MediaPlaylist &from, const QUuid &after, const QSet<QUuid> &skipping, bool wraps);
    void markPlayed(const QUuid &id, const QUuid &playlist) { played[playlist].insert(id); }

    struct ImportResult { QList<QUuid> added; QStringList skipped, failed; int elsewhere = 0; };
    static std::optional<MediaItem::Kind> kind(const QString &path);
    /// The endings a file dialog offers, as "*.mp4 *.mov".
    static QString patterns(std::optional<MediaItem::Kind> k);
    /// Folders are opened; files that are not media stay in the list, so that they can be named.
    static QStringList files(const QStringList &paths);
    /// Adds files to a playlist. Sound goes to audio playlists and pictures to media playlists, wherever they were dropped.
    void add(const QStringList &paths, const QUuid &playlist, const QUuid &before, std::function<void(const ImportResult &)> done);

    QList<MediaItem> missing() const;
    /// Points an item, and every other one that used the same file, to a new place.
    void relink(const QUuid &id, const QString &path);
    /// Files in a folder that match missing ones by name. The same kind is required; an exact name wins over a different ending.
    static QHash<QString, QString> matches(const QList<MediaItem> &items, const QString &folder);
    void relinkMissing(const QString &folder, std::function<void(int found)> done);

    QUuid addInput(const QString &name, const QString &device);

    AppContext *const context;
    SettingsBox *const settings;
    MediaCatalog *const catalog;
private:
    void set(const QList<MediaPlaylist> &l) { context->workspace()->media.set(l); }
    QString unique(const QString &name, bool audio) const;
    ImportResult place(const QList<MediaItem> &pictures, const QList<MediaItem> &sounds, const QUuid &playlist, const QUuid &before, ImportResult r);
    QHash<QUuid, QList<QUuid>> bags;
    QHash<QUuid, QSet<QUuid>> played;
};

} // namespace amvon
