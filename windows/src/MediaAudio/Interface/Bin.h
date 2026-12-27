#pragma once
#include "Core/RowList.h"
#include "Parts.h"

namespace amvon::mediaui {

/// A list of files with its playlists: the media bin, the audio bin, or the tracks of a DJ playlist.
class Bin : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    /// The chosen playlist. Empty: everything.
    Q_PROPERTY(QString playlist READ playlist WRITE setPlaylist NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(bool showsInputs READ showsInputs NOTIFY changed)
    Q_PROPERTY(bool hasPlaylist READ hasPlaylist NOTIFY changed)
    Q_PROPERTY(bool shuffles READ shuffles WRITE setShuffles NOTIFY changed)
    Q_PROPERTY(bool repeats READ repeats WRITE setRepeats NOTIFY changed)
    /// Files of this bin that are not where they were.
    Q_PROPERTY(int missing READ missing NOTIFY changed)
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY changed)
    /// Everything, the inputs, the playlists and their folders.
    Q_PROPERTY(amvon::RowList *places READ places CONSTANT)
    Q_PROPERTY(amvon::RowList *items READ items CONSTANT)
    Q_PROPERTY(QStringList selection READ selected NOTIFY selectionChanged)
    Q_PROPERTY(QString anchor READ anchorKey NOTIFY selectionChanged)
    /// What is on air of it: a picture or video, an input.
    Q_PROPERTY(QStringList onAir READ onAir NOTIFY onAirChanged)
public:
    enum class Kind { Media, Audio, DJ };
    Bin(MediaEngine *e, Kind k);
    const Kind kind;

    QString playlist() const { return chosen.isNull() ? QString() : text(chosen); }
    void setPlaylist(const QString &id) { choose(QUuid(id)); }
    void choose(const QUuid &id);
    /// The playlist whose files are shown, when it is one.
    const MediaPlaylist *current() const;
    QUuid currentID() const { const auto *p = current(); return p ? p->id : QUuid(); }
    QList<MediaPlaylist> lists() const { return kind == Kind::DJ ? engine->library.djPlaylists() : engine->library.playlists(kind == Kind::Audio); }
    QString title() const;
    bool showsInputs() const { return chosen == MediaPlaylist::inputsID(); }
    bool hasPlaylist() const { return current() != nullptr; }
    bool shuffles() const { const auto *p = current(); return p && p->shuffles == true; }
    bool repeats() const { const auto *p = current(); return p && p->repeats == true; }
    void setShuffles(bool on) { if (const auto id = currentID(); !id.isNull()) engine->library.changePlaylist(id, [on](MediaPlaylist &p) { p.shuffles = on ? std::optional(true) : std::nullopt; }); }
    void setRepeats(bool on) { if (const auto id = currentID(); !id.isNull()) engine->library.changePlaylist(id, [on](MediaPlaylist &p) { p.repeats = on ? std::optional(true) : std::nullopt; }); }
    int missing() const { return lost; }
    const QString &search() const { return words; }
    void setSearch(const QString &s) { if (s == words) return; words = s; reload(); }
    RowList *places() { return &placeRows; }
    RowList *items() { return &itemRows; }

    // MARK: Selection
    const QList<QUuid> &selection() const { return picked; }
    QStringList selected() const { QStringList r; for (const auto &i : picked) r.append(text(i)); return r; }
    const QUuid &anchor() const { return start; }
    QString anchorKey() const { return start.isNull() ? QString() : text(start); }
    void select(const QList<QUuid> &ids, const QUuid &anchor);
    /// A plain click plays, Ctrl adds or removes, Shift extends.
    Q_INVOKABLE void click(const QString &key, int modifiers);
    /// The arrow keys: they move through the list without playing. Returns the row it is on.
    Q_INVOKABLE int step(int by, bool extends = false);
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void play(const QString &key);
    Q_INVOKABLE void playAnchor() { if (!start.isNull()) play(text(start)); }
    /// What an action on an item applies to: the whole selection when the item is part of it.
    QSet<QUuid> targets(const QUuid &id) const { return picked.contains(id) ? QSet<QUuid>(picked.begin(), picked.end()) : QSet<QUuid>{id}; }
    Q_INVOKABLE void removeSelection() { remove(QSet<QUuid>(picked.begin(), picked.end())); }
    void remove(const QSet<QUuid> &ids);

    // MARK: Files
    /// Reads length and size of what comes into view.
    Q_INVOKABLE void want(const QString &key);
    /// Files may have come or gone.
    Q_INVOKABLE void look();
    Q_INVOKABLE void addFiles();
    Q_INVOKABLE bool paste();
    Q_INVOKABLE void copy() const;
    /// Starts dragging an item and everything chosen with it.
    Q_INVOKABLE void drag(const QString &key, QQuickItem *from);
    Q_INVOKABLE void dragPlaylist(const QString &id, QQuickItem *from);
    /// Whether something that is dragged over this bin can be dropped, and as what: "items", "files", "playlist" or nothing.
    Q_INVOKABLE QString accepts(const QStringList &formats) const;
    /// Drops in front of an item, or at the end.
    Q_INVOKABLE bool drop(const QString &what, const QList<QUrl> &urls, const QString &before);
    /// Drops on a playlist in the list of places.
    Q_INVOKABLE bool dropOn(const QString &playlist, const QString &what, const QList<QUrl> &urls);
    Q_INVOKABLE void toggleFolder(const QString &name);

    QUuid addPlaylist(const QString &name = QStringLiteral("Playlist"));
signals:
    void changed();
    void selectionChanged();
    void onAirChanged();
private:
    QStringList onAir() const;
    QList<MediaItem> shown() const;
    void reload();
    std::unique_ptr<QMimeData> carry(const QUuid &id) const;
    MediaEngine *engine;
    QUuid chosen, start;
    QList<QUuid> picked;
    QString words;
    int lost = 0;
    QSet<QString> closed;
    RowList placeRows, itemRows;
    QTimer later;
    static inline QList<QUuid> dragged;
    static inline QUuid draggedPlaylist;
};

} // namespace amvon::mediaui
