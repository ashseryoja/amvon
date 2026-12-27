#pragma once
#include "Core/Feature.h"
#include "Core/Models.h"
#include "Interchange/Report.h"
#include "Interchange/Work.h"
#include <QDateTime>

namespace amvon {

/// Contents of an Amvon bundle: a ZIP with this list as `manifest.json`, presentations unchanged, media and themes beside them.
struct BundleManifest {
    struct Song { QString path, library; template<class V, class S> static void fields(V &v, S &s) { v("path", s.path); v("library", s.library); } };
    struct Media { QString path, original; qint64 bytes = 0; template<class V, class S> static void fields(V &v, S &s) { v("path", s.path); v("original", s.original); v("bytes", s.bytes); } };
    static constexpr int current = 1;
    static QString kind() { return QStringLiteral("amvon-bundle"); }
    QString format = kind();
    int version = current;
    QString name, created;
    QList<Song> presentations;
    QList<Media> media;
    QStringList themes;
    /// Paths of presentations and media in these lists are paths inside the bundle.
    QList<Playlist> playlists;
    QList<MacroSpec> macros;
    QList<TimerSpec> timers;
    QList<PropSpec> props;
    QList<ClearGroupSpec> clearGroups;
    template<class V, class S> static void fields(V &v, S &s)
    {
        v("format", s.format); v("version", s.version); v("name", s.name); v("created", s.created); v("presentations", s.presentations); v("media", s.media); v("themes", s.themes);
        v("playlists", s.playlists); v("macros", s.macros); v("timers", s.timers); v("props", s.props); v("clearGroups", s.clearGroups);
    }
    QByteArray encoded() const;
};

/// Everything about the workspace a bundle may need, taken in the main thread.
struct BundleSource {
    QString name;
    struct Song { QString path, library; };
    QList<Song> songs;
    std::optional<Playlist> playlist;
    QStringList themes;
    QList<MacroSpec> macros;
    QList<TimerSpec> timers;
    QList<PropSpec> props;
    QList<ClearGroupSpec> clearGroups;
    QString mediaFolder, themesFolder;
    BundleSource(const QString &name, const QStringList &songs, const std::optional<Playlist> &playlist, const QStringList &themes, const Workspace &ws);
};

namespace bundles {
inline const QString extension = QStringLiteral("amvonbundle");
/// Also opened: archives other programs make of `.pro` files and their media.
inline const QStringList extensions{extension, QStringLiteral("probundle"), QStringLiteral("proplaylist")};
Report write(const BundleSource &s, const QString &path, const StopSign &sign = {}, const ProgressReport &progress = {});

/// What a bundle holds, for the preview. Reading it changes nothing.
struct Contents {
    struct Song { QString entry, title, library; };
    QString name;
    QList<Song> songs;
    int media = 0;
    qint64 bytes = 0;
    QStringList playlists, themes;
    int macros = 0;
    std::optional<BundleManifest> manifest;
};
Contents contents(const QString &path);
/// `library` puts everything into one library; nothing keeps the libraries of the bundle. Works in any thread.
Report read(const QString &path, const std::optional<QString> &library, ConflictPolicy policy, AppContext *context, const StopSign &sign = {}, const ProgressReport &progress = {});
}

} // namespace amvon
