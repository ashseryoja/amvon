#pragma once
#include "Workspace.h"
#include <QSet>
#include <QTimer>

namespace amvon {

/// An open presentation with undo and autosave.
class PresentationDocument : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QString path READ path CONSTANT)
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(bool announcement READ isAnnouncement NOTIFY contentChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY undoChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY undoChanged)
    Q_PROPERTY(QString undoName READ undoName NOTIFY undoChanged)
    Q_PROPERTY(QString redoName READ redoName NOTIFY undoChanged)
public:
    static PresentationDocument *open(const QString &path, const QString &backups, QObject *parent, QString *error = nullptr);
    const QString &path() const { return file; }
    /// The file name without its ending: what the user sees.
    QString name() const;
    const ProPresentation &content() const { return current; }
    bool isAnnouncement() const { return current.isAnnouncement(); }
    /// The only way to change a document: records undo and schedules a save. `name` completes "Undo …".
    void edit(const QString &name, const std::function<void(ProPresentation &)> &change);
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    bool canUndo() const { return !undone.isEmpty(); }
    bool canRedo() const { return !redone.isEmpty(); }
    QString undoName() const { return undone.isEmpty() ? QString() : undone.last().name; }
    QString redoName() const { return redone.isEmpty() ? QString() : redone.last().name; }
    /// When the change that undo or redo would take was made, compared with those of the lists: see `UndoHub::turn`.
    quint64 undoTurn() const { return undone.isEmpty() ? 0 : undone.last().turn; }
    quint64 redoTurn() const { return redone.isEmpty() ? 0 : redone.last().turn; }

    /// Arrangement to follow instead of the one saved in the file, for example the one a playlist item asks for. An empty string means group order.
    const std::optional<QString> &arrangement() const { return followed; }
    void setArrangement(const std::optional<QString> &a);
    /// Slides in the running order in use. `LiveSlide::index` and `CommandCenter::show(position:)` count in this list.
    const QList<ProPresentation::Step> &sequence() const;
    /// Where a slide stands in that list, or −1. `position` picks one occurrence when an arrangement repeats its group, and counts only while that slide is still there.
    int place(const QString &cue, std::optional<int> position = std::nullopt) const;

    const QString &error() const { return problem; }
    /// True while an edit waits to be saved or could not be saved.
    bool hasUnsavedChanges() const { return pending.isActive() || !problem.isEmpty(); }
    /// Takes over a change made by another program. With unsaved edits it does nothing: saving then reports the conflict.
    void pickUpOutsideChange();
    /// Saves and remembers what went wrong in `error`.
    bool save();
    bool reloadFromDisk();
    void discard() { pending.stop(); }
signals:
    void contentChanged();
    void arrangementChanged();
    void errorChanged();
    void undoChanged();
private:
    PresentationDocument(const QString &path, const QString &backups, QObject *parent);
    struct Version { ProPresentation content; QString name; quint64 turn = 0; };
    void apply(const ProPresentation &next);
    void setError(const QString &e);
    QString trySave();
    QString file, backups, problem;
    ProPresentation current;
    QByteArray onDisk;
    bool hasBackup = false;
    QTimer pending;
    QList<Version> undone, redone;
    std::optional<QString> followed;
    mutable std::optional<QList<ProPresentation::Step>> steps;
};

class DocumentStore : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(amvon::PresentationDocument *current READ current WRITE setCurrent NOTIFY currentChanged)
public:
    explicit DocumentStore(Workspace *ws, QObject *parent = nullptr) : QObject(parent), ws(ws) {}
    /// The presentation, opened if needed. Nothing when the file cannot be read.
    PresentationDocument *document(const QString &path, QString *error = nullptr);
    /// The presentation if it is open already, without opening it.
    PresentationDocument *opened(const QString &path) const;
    PresentationDocument *create(const QString &name, const Library &library, QString *error = nullptr);
    /// Forgets a presentation whose file was moved or deleted. Unsaved edits are dropped, so save first if they matter.
    void close(const QString &path);
    /// Answers with those that could not be saved.
    QList<PresentationDocument *> saveAll();
    PresentationDocument *current() const { return shown; }
    void setCurrent(PresentationDocument *d);
    /// Identifiers of the slides (cues) selected in show mode. The quick style popover works on these, or on the whole presentation when empty.
    const QSet<QString> &selectedCues() const { return selected; }
    void setSelectedCues(const QSet<QString> &s) { if (s == selected) return; selected = s; emit selectedCuesChanged(); }
signals:
    void currentChanged();
    void selectedCuesChanged();
    /// A document appeared or went away.
    void openChanged();
    /// A presentation could not be saved. Sent again only when the reason is another one.
    void failed(amvon::PresentationDocument *document, const QString &why);
private:
    static QString key(const QString &path) { return files::standard(path).toLower(); }
    Workspace *ws;
    QHash<QString, PresentationDocument *> open;
    PresentationDocument *shown = nullptr;
    QSet<QString> selected;
};

} // namespace amvon
