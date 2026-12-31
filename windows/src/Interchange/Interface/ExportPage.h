#pragma once
#include "Core/RowList.h"
#include <QObject>
#include <QSet>
#include <QUuid>
#include <QVariant>
#include <qqmlregistration.h>

namespace amvon {

class PagesModel;

/// The page “Export”: which presentations, or which playlist.
class ExportModel : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(bool usesPlaylist READ usesPlaylist WRITE setUsesPlaylist NOTIFY changed)
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY changed)
    /// Rows of {isLibrary, name, on}; the key is the path or the name of the library.
    Q_PROPERTY(amvon::RowList *songs READ songs CONSTANT)
    Q_PROPERTY(bool empty READ isEmpty NOTIFY changed)
    Q_PROPERTY(int chosen READ chosenCount NOTIFY changed)
    /// [{id, name, count}]
    Q_PROPERTY(QVariantList playlists READ playlists NOTIFY changed)
    Q_PROPERTY(QString playlist READ playlist WRITE setPlaylist NOTIFY changed)
    Q_PROPERTY(bool ready READ isReady NOTIFY changed)
    /// [{id, title, symbol, help}]
    Q_PROPERTY(QVariantList formats READ formats CONSTANT)
public:
    explicit ExportModel(PagesModel *p);
    /// The page is about to be seen: takes the open presentation if nothing was chosen.
    Q_INVOKABLE void appear();
    Q_INVOKABLE void toggle(const QString &path);
    /// All presentations of a library, or none if all of them are chosen.
    Q_INVOKABLE void toggleLibrary(const QString &name);
    Q_INVOKABLE void start();
    /// Only the presentation in the show view, or the playlist.
    void begin(bool playlist);
    bool usesPlaylist() const { return withPlaylist; }
    void setUsesPlaylist(bool v) { withPlaylist = v; emit changed(); }
    const QString &search() const { return words; }
    void setSearch(const QString &v) { words = v; show(); }
    RowList *songs() { return &list; }
    bool isEmpty() const { return all.isEmpty(); }
    int chosenCount() const { return int(picked.size()); }
    QVariantList playlists() const;
    QString playlist() const { return amvon::text(list_); }
    void setPlaylist(const QString &v) { list_ = QUuid(v); emit changed(); }
    bool isReady() const;
    QVariantList formats() const;
signals:
    void changed();
private:
    void read();
    void show();
    struct Library { QString name; QStringList songs; };
    PagesModel *const pages;
    RowList list{{"isLibrary", "name", "on"}};
    QList<Library> all;
    QSet<QString> picked; ///< by `medialink::key`
    QUuid list_;
    QString words;
    bool withPlaylist = false;
};

} // namespace amvon
