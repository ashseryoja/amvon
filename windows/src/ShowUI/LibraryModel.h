#pragma once
#include "FolderWatcher.h"
#include "Libraries.h"
#include "LibrarySearch.h"
#include "PlanFiles.h"
#include "PlaylistRunner.h"
#include "Playlists.h"
#include "RowDrop.h"
#include "RowSelection.h"
#include "SideList.h"
#include <QThreadPool>

namespace amvon {

class OnAir;
class SlideList;
class SlideSelection;

/// The sidebar: which library or playlist is looked at, what is in it, and opening it. In QML: `Show.library`.
/// The search, what can be done to libraries and playlists, going through a playlist, and dragging are parts of their own.
class LibraryModel : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(amvon::LibrarySearch *search MEMBER search CONSTANT)
    Q_PROPERTY(amvon::Libraries *libraries MEMBER libraries CONSTANT)
    Q_PROPERTY(amvon::Playlists *plans MEMBER plans CONSTANT)
    Q_PROPERTY(amvon::RowDrop *drop MEMBER drop CONSTANT)
    Q_PROPERTY(amvon::SideList *sources MEMBER sources CONSTANT)
    Q_PROPERTY(amvon::SideList *rows MEMBER rows CONSTANT)
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)
    /// "library", "playlist" or nothing.
    Q_PROPERTY(QString kind READ kind NOTIFY contentChanged)
    Q_PROPERTY(QString name READ name NOTIFY contentChanged)
    Q_PROPERTY(QString heading READ heading NOTIFY contentChanged)
    /// Nothing is in it, apart from what the filter hides.
    Q_PROPERTY(bool isEmpty READ isEmpty NOTIFY contentChanged)
    Q_PROPERTY(QVariantList libraryNames READ libraryNames NOTIFY contentChanged)
    /// Where new presentations go: the open library, or the first of the workspace's own.
    Q_PROPERTY(QString targetPath READ targetPath NOTIFY contentChanged)
public:
    using Source = ListSource;
    using Place = PlaylistRunner::Place;
    struct File { QString path, name, folded, key; bool operator==(const File &o) const { return path == o.path; } };

    LibraryModel(AppContext *c, OptionsModel *o, Questions *q, SlideList *s, SlideSelection *chosen, const OnAir *a, QObject *parent = nullptr);
    ~LibraryModel() override;

    LibrarySearch *const search;
    Libraries *const libraries;
    Playlists *const plans;
    PlanFiles *const homes;
    PlaylistRunner *const runner;
    RowDrop *const drop;
    SideList *const sources, *const rows;

    // What is looked at
    const Source &source() const { return shown; }
    void setSource(const Source &s);
    const Library *library() const { return shown.kind == Source::Kind::Library ? libraries->find(shown.path) : nullptr; }
    const Playlist *currentPlaylist() const { return shown.kind == Source::Kind::Playlist ? plans->find(shown.list) : nullptr; }
    QString targetPath() const;
    QVariantList libraryNames() const;
    /// The files of the library being looked at, and those of them the filter lets through.
    const QList<File> &presentations() const { return list; }
    const QList<File> &visible() const { return seen; }
    QString kind() const { return library() ? QStringLiteral("library") : currentPlaylist() ? QStringLiteral("playlist") : QString(); }
    QString name() const;
    QString heading() const;
    bool isEmpty() const;
    /// Part of a name: narrows the list of the library being looked at. The search on top is another thing, it reads the words of every library.
    const QString &filter() const { return part; }
    void setFilter(const QString &f);
    /// Something changed on disk: lists, open presentations, themes and the index follow.
    void refresh();
    /// True while files are read in the background: for tests.
    bool isBusy() const { return search->isBusy() || homes->isBusy() || lister.activeThreadCount(); }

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
    /// Another presentation is open now, whoever opened it.
    void documentOpened();
    /// Remembers the arrangement for the playlist entry the document was opened from. False when it was opened by itself.
    bool setArrangement(const std::optional<QString> &id, PresentationDocument *d);

    // Rows
    /// Rows selected in the list: file paths in a library, item identifiers in a playlist.
    const QSet<QString> &picked() const { return chosen.ids; }
    void setPicked(const QSet<QString> &p) { RowSelection r; r.select(p, p.size() == 1 ? *p.constBegin() : QString()); setChosen(r); }
    /// Delete in the sidebar, for what was clicked last: entries leave their playlist; presentations and whole playlists go once that was confirmed. Libraries only through their menu.
    void removeChosen();
    /// The clicked row, or all selected ones when it is one of them.
    QStringList pathsOf(int row) const;
    QSet<QUuid> itemsOf(int row) const;
    /// What a drop brings: dragging one of several selected presentations takes all of them.
    QStringList dropped(const QStringList &paths) const;
    const PlaylistItem *itemAt(int row) const;
    /// The same for a row reached with the keyboard.
    Q_INVOKABLE void removeRow(int row);
    Q_INVOKABLE void removeSource(int row);
    Q_INVOKABLE void clickSource(int row);
    /// A plain click selects one row and opens it, Ctrl toggles, Shift extends.
    Q_INVOKABLE void clickRow(int row, int modifiers);
    Q_INVOKABLE void clickFound(int row) { const auto &h = search->hits(); if (row >= 0 && row < h.size()) open(SearchHit(h[row])); }
    /// Return in one of the two fields: opens the first match.
    Q_INVOKABLE bool openFirst() { return !seen.isEmpty() && open(QString(seen.first().path)); }
    Q_INVOKABLE bool openFirstFound();
    /// Nothing was found by name: the same words in the search on top.
    Q_INVOKABLE void searchEverywhere();
    Q_INVOKABLE void addPresentations();
    static QString key(const QString &path) { return files::standard(path).toLower(); }
signals:
    void contentChanged();
    void filterChanged();
    void focusSearch();
    void focusFilter();
    /// Scroll so that this row can be seen; `center`: the whole list came back.
    void reveal(int row, bool center);
    /// The operator works here now.
    void touched();
    /// A presentation was opened from here: its slides take the keys.
    void wantsKeys();
    /// The files were looked through again.
    void refreshed();
private:
    /// The same library or playlist as it is now, if it is still there.
    std::optional<Source> known(const std::optional<Source> &s) const;
    Source first() const { return libraries->all().isEmpty() ? Source() : Source::library(libraries->all().first().path); }
    void setChosen(const RowSelection &r);
    /// The row of what is open is the chosen one, and no other: the list never points at a song whose slides are not here.
    void mark(const QString &path, const std::optional<Place> &at);
    /// Opens a presentation that was just made.
    void take(PresentationDocument *fresh);
    /// The entry the open presentation was opened from; nothing when it was opened by itself.
    const PlaylistItem *openEntry() const;
    void takeLibraries();
    void watchFolders();
    void refreshFiles();
    void takeFiles(const QStringList &paths);
    void narrow();
    void makeRoom(const QStringList &paths);
    void playlistsChanged();
    void lookForMissing() { if (const auto *p = currentPlaylist()) homes->look(p->items); }
    void buildSources();
    void buildRows();
    SideRow rowOf(const PlaylistItem &i, bool isOpen) const;

    AppContext *context;
    OptionsModel *options;
    Questions *questions;
    SlideList *slides;
    SlideSelection *selection;
    const OnAir *air;
    FolderWatcher watcher;
    QThreadPool lister;
    Source shown;
    QList<File> list, seen;
    QHash<QString, QStringList> listed; ///< of folders outside, as they were last seen
    quint64 listing = 0;
    QString part;
    RowSelection chosen;
    /// What was clicked last: something in the list, the library or playlist itself, or a folder of playlists.
    enum class Clicked { Row, Source, Folder };
    Clicked clicked = Clicked::Row;
    QSet<QString> announcing;
};

} // namespace amvon
