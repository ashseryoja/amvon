#pragma once
#include "OptionsModel.h"
#include "Questions.h"

namespace amvon {

/// Everything that can be done to the playlists, their folders and entries. Each change is one step of undo. In QML: `Show.library.plans`.
class Playlists : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
public:
    Playlists(AppContext *c, OptionsModel *o, Questions *q, QObject *parent = nullptr) : QObject(parent), context(c), options(o), questions(q) {}

    const QList<Playlist> &all() const { return context->workspace()->playlists.items(); }
    const Playlist *find(const QUuid &id) const { return context->workspace()->playlists.find(id); }

    // Playlists
    QUuid add(const QString &name, const std::optional<QString> &folder = {});
    void ask(const std::optional<QString> &folder = {});
    void rename(const Playlist &p);
    void duplicate(const Playlist &p);
    void remove(const Playlist &p);
    /// Into a folder, or out of the one it is in. It keeps its place in the list.
    void move(const QUuid &id, const std::optional<QString> &folder);
    /// Beside another playlist, before or after it, and into the same folder.
    void move(const QUuid &id, const QUuid &beside, bool after);

    // Folders of playlists
    QStringList folders() const;
    bool isClosed(const QString &folder) const { return options->now().closedFolders.contains(folder); }
    void toggleFolder(const QString &f);
    void newFolder(const Playlist &p);
    void renameFolder(const QString &f);
    /// Without a name the folder goes and its playlists stay.
    void renameFolder(const QString &f, const std::optional<QString> &name);

    // Entries
    static std::optional<PlaylistItem> item(const QString &path);
    /// Adds files before an entry, or at the end. A single presentation dropped on a placeholder fills it.
    bool insert(const QStringList &paths, const QUuid &list, const QUuid &before = {}, bool filling = false);
    void insert(const QList<PlaylistItem> &items, const QUuid &list, const QUuid &before = {});
    void moveItems(const QSet<QUuid> &ids, const QUuid &list, const QUuid &before);
    /// To the end of another playlist, or a copy there.
    void moveItems(const QSet<QUuid> &ids, const QUuid &from, const QUuid &to, bool copying);
    void removeItems(const QSet<QUuid> &ids, const QUuid &list);
    void addHeader(const QUuid &list, const QUuid &before = {});
    void addPlaceholder(const QUuid &list, const QUuid &before = {});
    void addMedia(const QUuid &list, const QUuid &before = {});
    void renameItem(const PlaylistItem &i, const QUuid &list);
    void setColor(const ProColor &c, const QUuid &item, const QUuid &list);
    void setArrangement(const QString &path, const std::optional<QString> &id, const QUuid &item, const QUuid &list);
    /// A song taken from the sheet that fills a playlist.
    Q_INVOKABLE void addPicked(const QString &path) { if (const auto &s = questions->sheet(); s.kind == Sheet::Kind::Pick) insert(QStringList{path}, s.playlist, s.before); }
signals:
    void created(const QUuid &list);
    void inserted(const QUuid &list, const QList<amvon::PlaylistItem> &items);
    /// Files came into a plan that may not be known yet.
    void filesAdded();
    void foldersChanged();
private:
    // Every change goes through these, so Ctrl+Z takes it back.
    void change(const QString &name, const std::function<void(QList<Playlist> &)> &f) { context->workspace()->playlists.edit(name, *context->undo(), f); }
    void change(const QString &name, const QUuid &list, const std::function<void(Playlist &)> &f) { context->workspace()->playlists.editItem(list, name, *context->undo(), f); }
    void change(const QString &name, const QUuid &item, const QUuid &list, const std::function<void(PlaylistItem &)> &f) { change(name, list, [&](Playlist &p) { for (auto &i : p.items) if (i.id == item) f(i); }); }

    AppContext *context;
    OptionsModel *options;
    Questions *questions;
};

} // namespace amvon
