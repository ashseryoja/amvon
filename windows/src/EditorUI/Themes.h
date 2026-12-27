#pragma once
#include "SlideEditor.h"
#include <QTimer>
#include <qqmlregistration.h>

namespace amvon::editor {

/// Theme files of the workspace: each is a folder with one file named `Theme`, in the same format ProPresenter uses.
class ThemeStore : public QObject {
    Q_OBJECT
public:
    explicit ThemeStore(Workspace *w, QObject *parent = nullptr);
    Workspace *const workspace;
    const QStringList &names() const { return list; }
    const QString &error() const { return problem; }
    void reload();
    QString folder(const QString &n) const { return workspace->themesPath() + u'/' + n; }
    QString file(const QString &n) const { return folder(n) + QStringLiteral("/Theme"); }
    /// A name that is free and safe as a path. Slashes make folders.
    QString free(const QString &wanted) const;
    /// The name it got; empty when it failed.
    QString create(const QString &wanted, const std::optional<ProTheme> &theme = std::nullopt);
    QString duplicate(const QString &n);
    /// Looks that use the theme follow its new name.
    QString rename(const QString &n, const QString &wanted);
    void remove(const QString &n);
    /// Where a theme is in use, for a warning before it goes.
    QStringList uses(const QString &n) const;
    /// Puts a folder into the Recycle Bin. Tests replace it, so that nothing of theirs ends up there.
    std::function<bool(const QString &path)> discard;
signals:
    void changed();
private:
    static QString clean(const QString &wanted);
    bool done(bool ok, const QString &why);
    void follow(const QString &n, const QString &to);
    QStringList list;
    QString problem;
};

namespace themes {
/// Two plain slides to begin with: words in the middle, and words with a line below.
ProTheme starter();
/// Writes a theme slide's look into slides of a presentation; all of them when `cues` is nothing.
void apply(const ProSlide &theme, PresentationDocument *doc, const std::optional<QSet<QString>> &cues);
}

/// One theme open for editing. Saves by itself a moment after every change; the first save of a session leaves a backup.
class ThemeHost : public EditorHost {
    Q_OBJECT
public:
    /// Nothing when the file cannot be read.
    static ThemeHost *open(const QString &name, const ThemeStore &store, QObject *parent = nullptr);
    const QString &name() const { return title; }
    const ProTheme &theme() const { return content; }
    const QString &error() const { return problem; }
    void save();
    bool canUndo() const override { return history.canUndo(); }
    bool canRedo() const override { return history.canRedo(); }
    QString undoName() const override { return history.undoName(); }
    void undo() override { if (history.canUndo()) take(history.undo(content)); }
    void redo() override { if (history.canRedo()) take(history.redo(content)); }
    QList<HostSlide> slides() const override;
    std::optional<ProSlide> slide(const QString &id) const override;
    void replace(const QString &id, const ProSlide &slide, const QString &action) override;
    QString insert(const std::optional<ProSlide> &slide, const QString &after, const QString &action) override;
    void remove(const QStringList &ids) override;
    void saveNow() override { save(); }
    bool canArrange() const override { return true; }
    void rename(const QString &id, const QString &name) override;
    void move(const QString &id, int by) override;
signals:
    void errorChanged();
private:
    ThemeHost(const QString &name, const QString &path, const QString &backups, const QByteArray &data, const ProTheme &theme, QObject *parent);
    void edit(const QString &action, const std::function<void(ProTheme &)> &change);
    void take(const ProTheme &t);
    int indexOf(const QString &id) const;
    QString title, path, backups, problem;
    QByteArray disk;
    ProTheme content;
    History<ProTheme> history;
    bool hasBackup = false;
    QTimer pending;
};

/// All themes with their slides, to choose from.
class ThemeShelf : public QObject {
    Q_OBJECT
    QML_ELEMENT
    /// [{name, slides: [{name, slide, ratio}]}]
    Q_PROPERTY(QVariantList themes READ themes NOTIFY changed)
public:
    using QObject::QObject;
    const QVariantList &themes() const { return list; }
    Q_INVOKABLE void reload();
signals:
    void changed();
private:
    QVariantList list;
};

/// What the window with the themes shows and does.
class ThemeDesk : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QStringList names READ names NOTIFY namesChanged)
    Q_PROPERTY(QString current READ current NOTIFY currentChanged)
    Q_PROPERTY(amvon::editor::SlideEditor *editor READ editor NOTIFY currentChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY problemChanged)
    /// The presentation a look can be put on, and how many of its slides are chosen in Show.
    Q_PROPERTY(QString presentation READ presentation NOTIFY targetChanged)
    Q_PROPERTY(int chosen READ chosen NOTIFY targetChanged)
public:
    explicit ThemeDesk(QObject *parent = nullptr) : ThemeDesk(AppContext::instance(), parent) {}
    ThemeDesk(AppContext *context, QObject *parent = nullptr);
    ~ThemeDesk() override;
    ThemeStore *themes() const { return store; }
    QStringList names() const { return store->names(); }
    QString current() const { return host ? host->name() : QString(); }
    SlideEditor *editor() const { return e; }
    QString problem() const { return !store->error().isEmpty() ? store->error() : host ? host->error() : QString(); }
    QString presentation() const;
    int chosen() const;
    Q_INVOKABLE void open(const QString &name);
    Q_INVOKABLE void create();
    Q_INVOKABLE void duplicate(const QString &name);
    Q_INVOKABLE void rename(const QString &name, const QString &wanted);
    Q_INVOKABLE void remove(const QString &name);
    /// "It goes to the Recycle Bin." or where it is still in use.
    Q_INVOKABLE QString warning(const QString &name) const;
    Q_INVOKABLE void reveal(const QString &name) const;
    /// Puts the slide being edited on the open presentation.
    Q_INVOKABLE void apply(bool onlyChosen);
    /// Writes down everything that waits.
    Q_INVOKABLE void save();
signals:
    void namesChanged();
    void currentChanged();
    void problemChanged();
    void targetChanged();
private:
    void show(const QString &name);
    AppContext *context;
    ThemeStore *store;
    ThemeHost *host = nullptr;
    SlideEditor *e = nullptr;
};

} // namespace amvon::editor
