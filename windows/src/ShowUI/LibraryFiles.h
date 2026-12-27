#pragma once
#include "Core/Feature.h"

namespace amvon {

/// Work with presentation files. Everything that points at a file, such as playlists and what is on air, follows when it moves.
/// Whatever does not work says why in `error` and changes nothing.
class LibraryFiles {
public:
    explicit LibraryFiles(AppContext *c) : context(c) {}
    /// Called before a folder moves or goes away: Windows does not move a folder that is being watched.
    std::function<void()> letGo;

    /// A name that is safe as a file name. Nothing when no letters are left.
    static std::optional<QString> clean(const QString &name, QString *error = nullptr);
    PresentationDocument *create(const QString &name, const Library &library, const ProSize &size, QString *error = nullptr);
    /// The new path of the file.
    std::optional<QString> rename(const QString &path, const QString &name, QString *error = nullptr);
    std::optional<QString> move(const QString &path, const Library &library, QString *error = nullptr);
    std::optional<QString> duplicate(const QString &path, const std::optional<Library> &library = {}, QString *error = nullptr);
    PresentationDocument *saveCopy(PresentationDocument *d, QString *error = nullptr);
    /// Moves files to the Recycle Bin.
    bool trash(const QStringList &paths, QString *error = nullptr, QStringList *where = nullptr);

    std::optional<Library> createLibrary(const QString &name, QString *error = nullptr);
    void addExternal(const QString &path);
    void removeExternal(const Library &l);
    std::optional<Library> renameLibrary(const Library &l, const QString &name, QString *error = nullptr);
    bool trashLibrary(const Library &l, QString *error = nullptr);
private:
    bool relocate(const QString &from, const QString &to, QString *error);
    void follow(const QString &from, const QString &to);
    bool settle(const QString &path, QString *error);
    AppContext *context;
};

} // namespace amvon
