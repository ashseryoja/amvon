#pragma once
#include <memory>
#include <functional>
#include <QHash>
#include "Models.h"
#include "Store.h"
#include <qqmlregistration.h>

namespace amvon {

namespace files {
/// Writes a file completely or not at all.
bool write(const QString &path, const QByteArray &data, QString *error = nullptr);
std::optional<QByteArray> read(const QString &path);
/// A file name every computer accepts: no characters, endings or names that Windows refuses.
QString safeName(const QString &name);
/// One spelling per file: absolute, forward slashes. Compare with `same`.
QString standard(const QString &path);
/// The same file, whatever the case of its letters: neither Windows nor a usual Mac disk tells them apart.
bool same(const QString &a, const QString &b);
/// "Song", "Song 2", "Song 3"…: the first that is free in this folder. `ending` with the dot.
QString freePath(const QString &folder, const QString &name, const QString &ending);
/// Names in the order people expect: 2 before 10, letters of any case together.
bool before(const QString &a, const QString &b);
} // namespace files

/// The folder with the user's songs, themes and lists.
class Workspace : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QString root READ rootPath CONSTANT)
public:
    explicit Workspace(const QString &root = defaultRoot(), QObject *parent = nullptr);
    const QString root;
private:
    // Before the lists themselves: each of them enters its name here.
    QList<StoreBase *> all;
    QList<std::pair<QString, QString>> untold;
    std::function<void(const QString &, const QString &)> told;
public:
    Store<Playlist> playlists;
    Store<MediaPlaylist> media;
    Store<TimerSpec> timers;
    Store<PropSpec> props;
    Store<MacroSpec> macros;
    Store<ClearGroupSpec> clearGroups;
    Store<ScreenSpec> screens;
    Store<LookSpec> looks;
    Store<MaskSpec> masks;
    Store<StageLayoutSpec> stageLayouts;
    Store<NamedColor> groupColors, slideLabels;
    Store<QString> externalLibraries;
    Store<MediaRules> mediaRules;

    QString rootPath() const { return root; }
    QString librariesPath() const { return root + QStringLiteral("/Libraries"); }
    QString themesPath() const { return root + QStringLiteral("/Themes"); }
    QString mediaPath() const { return root + QStringLiteral("/Media"); }
    QString backupsPath() const { return root + QStringLiteral("/Backups"); }
    /// For settings of a module's own: Settings/<name>.json
    QString settingsPath(const QString &name) const { return root + QStringLiteral("/Settings/") + name + QStringLiteral(".json"); }
    static QString defaultRoot();

    const QList<Library> &libraries() const { return found; }
    void reloadLibraries();
    QStringList presentations(const Library &l) const;
    /// Theme name is its path below Themes, for example "Lyrics/Lower third".
    std::optional<ProTheme> theme(const QString &name) const;
    QStringList themeNames() const;
    std::optional<ProSlide> themeSlide(const std::optional<ThemeReference> &r) const;
    /// Where a presentation is now: the path itself, or the file of the same library and name when the workspace came from another computer.
    QString locate(const QString &presentation) const { return locate(presentation, found); }
    /// The same for any thread: `among` is a copy of `libraries()`.
    static QString locate(const QString &presentation, const QList<Library> &among);

    bool copiesMedia() const { return !mediaRules.items().isEmpty() && mediaRules.items().first().copiesFiles; }
    void setCopiesMedia(bool on) { mediaRules.set({MediaRules{on}}); }
    /// The place to link an added file from: its own, or a copy in the workspace if that is what the user chose. `passing`: the file is about to disappear.
    std::optional<QString> home(const QString &file, bool passing = false, QString *error = nullptr) const;
    /// The operating system removes such files by itself. A link to one would soon break.
    static bool isPassing(const QString &file);
    /// Copies a file next to the others of the folder, or finds the same file there.
    static std::optional<QString> copy(const QString &file, const QString &folder, QString *error = nullptr);
    /// Every list of settings that is saved in the workspace, also those of the modules. Quitting and backups go through it.
    const QList<StoreBase *> &lists() const { return all; }
    StoreBase *list(const QString &name) const { for (auto *s : all) if (s->name() == name) return s; return nullptr; }
    /// Called by a list when it is made with this workspace as its home.
    void keep(StoreBase *list);
    /// `f` hears when a list could not be read or written: what happened, and the file where the old contents are kept. What happened before is told at once.
    void onTrouble(std::function<void(const QString &, const QString &)> f);
    /// Writes everything that waits.
    void flush();
    static QList<NamedColor> defaultGroups();
signals:
    void librariesChanged();
    /// The folders of the libraries were read again: there may be other songs in them, also where `librariesChanged` says nothing.
    void librariesRead();
private:
    QList<Library> found;
    struct Folder;
    QHash<QString, std::shared_ptr<Folder>> folders;
    bool isThere(const QString &folder);
    void list(const std::function<bool(const QString &)> &isThere);
};

} // namespace amvon
