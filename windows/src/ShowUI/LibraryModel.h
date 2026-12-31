#pragma once
#include "FolderWatcher.h"
#include "LibraryFiles.h"
#include "Options.h"
#include "RowSelection.h"
#include "Rows.h"
#include "SearchIndex.h"
#include <QColor>
#include <QThreadPool>

namespace amvon {

class ShowModel;
}
class QQuickItem;
namespace amvon {

/// A row of the sidebar, whatever it stands for.
struct SideRow {
    /// Different for every row: a path, an identifier.
    QString key;
    /// head, library, playlist, folder, hint · presentation, media, header, placeholder · hit
    QString kind, name, symbol, detail;
    QColor color = Qt::transparent;
    bool picked = false, open = false, live = false, announced = false, announces = false, missing = false, inset = false;
    bool operator==(const SideRow &) const = default;
};
class SideList : public RowModel<SideRow> {
    Q_OBJECT
    QML_ANONYMOUS
public:
    enum Role { KeyRole = Qt::UserRole, KindRole, NameRole, SymbolRole, DetailRole, ColorRole, PickedRole, OpenRole, LiveRole, AnnouncedRole, AnnouncesRole, MissingRole, InsetRole };
    using RowModel::RowModel;
    QVariant data(const QModelIndex &i, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    void setRows(const QList<SideRow> &next);
    int rowOf(const QString &key) const { for (int i = 0; i < rows.size(); ++i) if (rows[i].key == key) return i; return -1; }
};

/// Libraries, playlists and search: what the sidebar shows and what "go on with the next entry" means. In QML: `Show.library`.
class LibraryModel : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(amvon::SideList *sources MEMBER sources CONSTANT)
    Q_PROPERTY(amvon::SideList *rows MEMBER rows CONSTANT)
    Q_PROPERTY(amvon::SideList *found MEMBER found CONSTANT)
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)
    /// "library", "playlist" or nothing.
    Q_PROPERTY(QString kind READ kind NOTIFY contentChanged)
    Q_PROPERTY(QString name READ name NOTIFY contentChanged)
    Q_PROPERTY(QString heading READ heading NOTIFY contentChanged)
    /// Nothing is in it, apart from what the filter hides.
    Q_PROPERTY(bool isEmpty READ isEmpty NOTIFY contentChanged)
    Q_PROPERTY(bool isIndexing READ isIndexing NOTIFY indexingChanged)
    Q_PROPERTY(QVariantList libraryNames READ libraryNames NOTIFY contentChanged)
    /// Where new presentations go: the open library, or the first of the workspace's own.
    Q_PROPERTY(QString targetPath READ targetPath NOTIFY contentChanged)
public:
    using Source = ListSource;
    struct Place { QUuid playlist, item; bool operator==(const Place &) const = default; };
    struct File { QString path, name, folded, key; bool operator==(const File &o) const { return path == o.path; } };

    explicit LibraryModel(ShowModel *s);
    ~LibraryModel() override;

    ShowModel *const show;
    AppContext *const context;
    LibraryFiles files_;
    LibraryFiles &files = files_;
    SearchIndex index;
    SideList *const sources, *const rows, *const found;

    const Source &source() const { return shown; }
    void setSource(const Source &s);
    const QList<Library> &libraries() const { return context->workspace()->libraries(); }
    const Library *library() const;
    const Playlist *currentPlaylist() const { return shown.kind == Source::Kind::Playlist ? playlist(shown.list) : nullptr; }
    const Library *targetLibrary() const;
    QString targetPath() const { const auto *l = targetLibrary(); return l ? l->path : QString(); }
    QVariantList libraryNames() const;
    /// The files of the library being looked at, and those of them the filter lets through.
    const QList<File> &presentations() const { return list; }
    const QList<File> &visible() const { return seen; }
    QString kind() const { return shown.kind == Source::Kind::Library && library() ? QStringLiteral("library") : currentPlaylist() ? QStringLiteral("playlist") : QString(); }
    QString name() const;
    QString heading() const;
    bool isEmpty() const;

    /// Part of a name: narrows the list of the library being looked at. The search on top is another thing, it reads the words of every library.
    const QString &filter() const { return part; }
    void setFilter(const QString &f);
    const QString &query() const { return asked; }
    void setQuery(const QString &q);
    const QList<SearchHit> &hits() const { return results; }
    bool isIndexing() const { return reading; }
    /// Rows selected in the list: file paths in a library, item identifiers in a playlist.
    const QSet<QString> &picked() const { return chosen.ids; }
    void setPicked(const QSet<QString> &p) { RowSelection r; r.select(p, p.size() == 1 ? *p.constBegin() : QString()); setChosen(r); }
    /// Something changed on disk: lists, open presentations, themes and the index follow.
    void refresh();
    /// True while files are read in the background: for tests.
    bool isBusy() const { return reading || reader.activeThreadCount() || seeker.activeThreadCount() || lister.activeThreadCount(); }

    // Announcements
    /// Files whose slides go to the announcements layer.
    bool isAnnouncement(const QString &path) const { return announcing.contains(key(path)); }
    /// The open presentation was read or changed, also by undo.
    void follow(PresentationDocument *d);
    /// Sends the slides of these presentations to the announcements layer, or back to the main one. What is on air stays where it is until the next slide.
    void setAnnouncement(bool on, const QStringList &paths);

    // Opening
    bool open(const QString &path, const std::optional<Place> &at = {}, const std::optional<QString> &arrangement = {});
    /// Click on a playlist entry: presentations open, media plays at once.
    void open(const PlaylistItem &item, const QUuid &list);
    void open(const SearchHit &h);
    const std::optional<Place> &openPlace() const { return opened; }
    const std::optional<Place> &shownPlace() const { return played; }
    const std::optional<Place> &announcedPlace() const { return playedOver; }

    // Going through a playlist
    /// A slide of the open presentation was shown, on the main layer or among the announcements.
    void noteShown(bool announced);
    bool isBetweenPresentations() const { return between; }
    /// One slide on or back within an announcement. After its last one the playlist goes on, and the announcement makes room for what follows.
    bool stepAnnouncement(PresentationDocument *d, int direction);

    // Files
    Q_INVOKABLE void newPresentation();
    Q_INVOKABLE void create(const QString &name, const QString &library, const QSizeF &size);
    void rename(const QString &path);
    void duplicate(const QStringList &paths);
    void move(const QStringList &paths, const Library &l);
    /// What a drop brings: dragging one of several selected presentations takes all of them.
    QStringList dropped(const QStringList &paths) const;
    /// Presentations dropped on a library. Those of another library move; files from elsewhere are copied, so the originals stay where they are.
    void bring(const QStringList &paths, const Library &l);
    void trash(const QStringList &paths);
    Q_INVOKABLE void newLibrary();
    void addFolder();
    void rename(const Library &l);
    void remove(const Library &l);

    // Playlists
    const QList<Playlist> &playlists() const { return context->workspace()->playlists.items(); }
    const Playlist *playlist(const QUuid &id) const { return context->workspace()->playlists.find(id); }
    QStringList folders() const;
    /// Every change of the plans goes through these, so Ctrl+Z takes it back.
    void change(const QString &name, const std::function<void(QList<Playlist> &)> &f) { context->workspace()->playlists.edit(name, *context->undo(), f); }
    void change(const QString &name, const QUuid &list, const std::function<void(Playlist &)> &f) { context->workspace()->playlists.editItem(list, name, *context->undo(), f); }
    void change(const QString &name, const QUuid &item, const QUuid &list, const std::function<void(PlaylistItem &)> &f) { change(name, list, [&](Playlist &p) { for (auto &i : p.items) if (i.id == item) f(i); }); }
    QUuid addPlaylist(const QString &name, const std::optional<QString> &folder = {});
    void newPlaylist(const std::optional<QString> &folder = {});
    void renamePlaylist(const Playlist &p);
    void duplicatePlaylist(const Playlist &p);
    void deletePlaylist(const Playlist &p);
    void newFolder(const Playlist &p);
    void renameFolder(const QString &f);
    /// Without a name the folder goes and its playlists stay.
    void renameFolder(const QString &f, const std::optional<QString> &name);
    void toggleFolder(const QString &f);
    /// Into a folder, or out of the one it is in. It keeps its place in the list.
    void movePlaylist(const QUuid &id, const std::optional<QString> &folder);
    /// Beside another playlist, before or after it, and into the same folder.
    void movePlaylist(const QUuid &id, const QUuid &beside, bool after);

    // Playlist entries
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
    void setColor(const ProColor &c, const QUuid &item, const QUuid &list);
    void renameItem(const PlaylistItem &i, const QUuid &list);
    /// Remembers the arrangement for the playlist entry the document was opened from. False when it was opened by itself.
    bool setArrangement(const std::optional<QString> &id, PresentationDocument *d);

    /// Where the file of an entry is now, also when the workspace came from another computer. Empty: it was not found.
    QString fileOf(const PlaylistItem &i) const;

    // Rows
    /// Plain click selects one row, Ctrl toggles, Shift extends. True for a plain click, which also opens.
    bool pick(const QString &id, Qt::KeyboardModifiers m);
    /// Delete in the sidebar, for what was clicked last: entries leave their playlist; presentations and whole playlists go once that was confirmed. Libraries only through their menu.
    void removeChosen();
    /// The clicked row, or all selected ones when it is one of them.
    QStringList pathsOf(int row) const;
    QSet<QUuid> itemsOf(int row) const;
    const PlaylistItem *itemAt(int row) const;
    /// The same for a row reached with the keyboard.
    Q_INVOKABLE void removeRow(int row);
    Q_INVOKABLE void removeSource(int row);
    Q_INVOKABLE void clickSource(int row);
    Q_INVOKABLE void clickRow(int row, int modifiers);
    Q_INVOKABLE void clickFound(int row);
    /// Return in one of the two fields: opens the first match.
    Q_INVOKABLE bool openFirst();
    Q_INVOKABLE bool openFirstFound();
    /// Nothing was found by name: the same words in the search on top.
    Q_INVOKABLE void searchEverywhere();
    Q_INVOKABLE void addPresentations();
    // The sheet that fills a playlist: [{path, name}] for some words
    Q_INVOKABLE void findForPick(const QString &words);
    Q_INVOKABLE void addPicked(const QString &path);
    // Dragging, see Dragging.cpp
    Q_INVOKABLE void dragRow(int row, QQuickItem *from);
    Q_INVOKABLE void dragSource(int row, QQuickItem *from);
    Q_INVOKABLE void dragFound(int row, QQuickItem *from);
    /// What is held over this library, playlist or folder: 0 it cannot be dropped, 1 it goes into it, 2 it lands beside it.
    Q_INVOKABLE int takes(int source, const QString &kind) const;
    /// `after`: behind it, for what lands beside it.
    Q_INVOKABLE void dropOnSource(int row, bool after, bool copying);
    /// A file held over a placeholder fills it.
    Q_INVOKABLE bool fills(int row, const QString &kind) const;
    /// Before this row, or at the end with −1. `into`: a placeholder is filled.
    Q_INVOKABLE void dropOnRow(int row, bool into);
    static QString key(const QString &path) { return files::standard(path).toLower(); }
signals:
    void contentChanged();
    void queryChanged();
    void filterChanged();
    void indexingChanged();
    void focusSearch();
    void focusFilter();
    /// Scroll so that this row can be seen; `center`: the whole list came back.
    void reveal(int row, bool center);
    void picksFound(const QVariantList &rows);
private:
    /// The same library or playlist as it is now, if it is still there.
    std::optional<Source> known(const std::optional<Source> &s) const;
    void setChosen(const RowSelection &r);
    /// The row of what is open is the chosen one, and no other: the list never points at a song whose slides are not here.
    void mark(const QString &path, const std::optional<Place> &at);
    /// The entry the open presentation was opened from; nothing when it was opened by itself.
    const PlaylistItem *openEntry() const;
    void takeLibraries();
    void watchFolders();
    void refreshFiles();
    void takeFiles(const QStringList &paths);
    void narrow();
    void makeRoom(const QStringList &paths);
    void reindex();
    void runSearch();
    void buildSources();
    void buildRows();
    void buildFound();
    void lookForMissing();
    void playlistsChanged();
    void attempt(const std::function<bool(QString *)> &f);
    void play(const PlaylistItem &item, const Place &at);
    void reachedEnd(int d);
    bool goOn(int d, const std::optional<Place> &from);
    PresentationDocument *detoured() const;

    FolderWatcher watcher;
    QThreadPool reader, seeker, lister;
    SearchIndex::Stop stopReading;
    Source shown;
    QList<File> list, seen;
    QHash<QString, QStringList> listed; ///< of folders outside, as they were last seen
    QHash<QString, QString> homes;       ///< where the files of the plan are, by what is written there; empty: nowhere
    QString part, asked;
    RowSelection chosen;
    /// What was clicked last: something in the list, the library or playlist itself, or a folder of playlists.
    enum class Clicked { Row, Source, Folder };
    Clicked clicked = Clicked::Row;
    QSet<QString> announcing;
    QList<SearchHit> results;
    std::optional<Place> opened, played, playedOver;
    /// Set while the playlist has gone on from the main slides into an announcement. "Next" then goes through that first, although the main slides are still there below it.
    struct Detour { QString announcement; std::optional<QUuid> over; };
    std::optional<Detour> detour;
    bool between = false, reading = false;
    quint64 asking = 0, listing = 0;
};

} // namespace amvon
