#pragma once
#include "LibraryFiles.h"
#include "Questions.h"

namespace amvon {

/// Everything that can be done to the libraries and the presentations in them, with the questions it takes. In QML: `Show.library.libraries`.
class Libraries : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
public:
    Libraries(AppContext *c, Questions *q, QObject *parent = nullptr) : QObject(parent), files(c), context(c), questions(q) {}
    LibraryFiles files;

    const QList<Library> &all() const { return context->workspace()->libraries(); }
    /// By its folder. Null when there is none.
    const Library *find(const QString &path) const;
    /// The first of the workspace's own.
    const Library *home() const;

    // Presentations
    Q_INVOKABLE void newPresentation();
    Q_INVOKABLE void create(const QString &name, const QString &library, const QSizeF &size);
    void rename(const QString &path);
    void duplicate(const QStringList &paths);
    void move(const QStringList &paths, const Library &l);
    /// Presentations dropped on a library. Those of another library move; files from elsewhere are copied, so the originals stay where they are.
    void bring(const QStringList &paths, const Library &l);
    void trash(const QStringList &paths);

    // Libraries
    Q_INVOKABLE void newLibrary();
    void addFolder();
    void rename(const Library &l);
    void remove(const Library &l);
signals:
    /// This library is meant now.
    void wanted(const QString &library);
    void created(amvon::PresentationDocument *d);
    void renamed(const QString &path);
    /// Something was done: the folders are not as they were.
    void changed();
    /// These files are new where they are.
    void added(const QStringList &paths);
private:
    /// Says why, when it did not work.
    void attempt(const std::function<bool(QString *)> &f);

    AppContext *context;
    Questions *questions;
};

} // namespace amvon
