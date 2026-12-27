#pragma once
#include "Config.h"
#include "Core/Feature.h"
#include "Interchange/Report.h"
#include "Interchange/Work.h"

namespace amvon {

namespace propresenter {

enum class Category { Libraries, Themes, Playlists, MediaPlaylists, Macros, Props, Timers, Groups, Labels, ClearGroups, Screens, Looks, StageLayouts };
inline constexpr Category allCategories[] = {Category::Libraries, Category::Themes, Category::Playlists, Category::MediaPlaylists, Category::Macros, Category::Props, Category::Timers, Category::Groups, Category::Labels, Category::ClearGroups, Category::Screens, Category::Looks, Category::StageLayouts};
inline size_t qHash(Category c, size_t seed = 0) { return ::qHash(int(c), seed); }
QString title(Category c);
QString symbol(Category c);

struct Inventory {
    struct Library { QString name; QStringList presentations, others; };
    QList<Library> libraries;
    QStringList themes;
    QHash<Category, int> counts;
    /// Macros that slides call although their definitions are gone: identifier, most common name, number of calls.
    struct Missing { QString id, name; int uses = 0; };
    QList<Missing> missingMacros;
    QStringList mediaFiles;
    qint64 mediaBytes = 0;
    int missingMedia = 0;
    QStringList damaged, problems;
    int presentationCount() const { int n = 0; for (const auto &l : libraries) n += int(l.presentations.size()); return n; }
};

/// A ProPresenter workspace on disk. Nothing here writes to it.
struct Source {
    QString root;
    explicit Source(const QString &root = {}) : root(root.isEmpty() ? root : files::standard(root)) {}
    /// Short, but enough to tell two of them apart.
    QString name() const;
    static bool looksLikeWorkspace(const QString &folder);
    /// Workspaces in the usual places, current versions first.
    static QList<Source> discover();
    static QList<Source> discover(const QStringList &places);
    /// The workspace meant by a folder the user has chosen: itself, or the only one inside.
    static std::optional<Source> inside(const QString &folder);
    /// Whether a folder belongs to ProPresenter's own data. Amvon never writes there.
    static bool contains(const QString &folder);
    QString file(const QString &path) const { return root + u'/' + path; }
    std::optional<QByteArray> settings(const QString &path) const;
    /// Theme name is its path below Themes.
    QStringList themeFolders() const;
    /// Looks through everything, including which media and macros the slides use.
    Inventory inventory(const StopSign &sign = {}, const ProgressReport &progress = {}) const;
    bool operator==(const Source &) const = default;
};

struct Options {
    QSet<Category> categories{std::begin(allCategories), std::end(allCategories)};
    /// Nothing means all of them.
    std::optional<QSet<QString>> libraries, themes;
    ConflictPolicy policy = ConflictPolicy::Skip;
    bool copiesMedia = false, createsMissingMacros = true, usesLiveLook = true;
};
/// Copies a ProPresenter workspace into ours. The source is only ever read. Works in any thread.
Report import(const Source &source, const Inventory &inventory, const Options &options, AppContext *context, const StopSign &sign = {}, const ProgressReport &progress = {});

}

} // namespace amvon
