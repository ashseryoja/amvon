#pragma once
#include <QObject>
#include <functional>
#include <memory>

namespace amvon {

class PresentationDocument;

/// One Ctrl+Z for the main window: it takes back whatever was changed last, in the open presentation or in the lists around it.
/// Playlists, media and what else is kept in a `Store` take part through `Store::edit(name, undo, …)`.
class UndoHub : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    /// `run` takes a change back, or makes it again, and answers with the step that does the opposite.
    struct Step { QString name; std::function<Step()> run; quint64 turn = 0; };
    /// Numbers the changes of everything that has an undo, so that the last one is known wherever it was made.
    static quint64 turn() { return ++turns; }

    void add(Step back);
    /// Everything changed in `f` is one step, and nothing that follows belongs to it.
    template<class F> void step(F f) { begin(); f(); end(); }
    /// The same `key` again within a second, and nothing else in between: still the same change, for example of something dragged or typed, so there is nothing new to remember.
    bool goesOn(const QString &key);
    /// After `add`: the change may still go on.
    void began(const QString &key);
    /// A value outside the lists, such as a setting: `put` writes it, undo writes the old one back. By value, because `from` is often the very thing `put` changes.
    template<class T> void change(const QString &name, const QString &key, const T from, const T to, std::function<void(const T &)> put)
    {
        if (from == to) return;
        if (!key.isEmpty() && goesOn(key)) { if (reached) *std::static_pointer_cast<T>(reached) = to; put(to); return; }
        put(to);
        const auto end = std::make_shared<T>(to);
        add(back<T>(name, std::make_shared<T>(from), end, put));
        if (!key.isEmpty()) { began(key); reached = end; }
    }

    /// `open`: the presentation in front. False when there is nothing to take back.
    bool undo(PresentationDocument *open = nullptr);
    bool redo(PresentationDocument *open = nullptr);
    bool canUndo(const PresentationDocument *open = nullptr) const;
    bool canRedo(const PresentationDocument *open = nullptr) const;
    /// What the next one takes back; empty when there is nothing.
    QString undoName(const PresentationDocument *open = nullptr) const;
    QString redoName(const PresentationDocument *open = nullptr) const;
    /// Takes back the last change of the lists, whatever was done in the open presentation since.
    bool undoLists();
    /// Forgets everything: what the steps were about is no longer there.
    void clear();
signals:
    /// The lists were changed, or something of them was taken back or made again.
    void changed();
private:
    template<class T> static Step back(const QString &name, const std::shared_ptr<T> &from, const std::shared_ptr<T> &to, const std::function<void(const T &)> &put) { return {name, [=] { put(*from); return back<T>(name, to, from, put); }}; }
    void begin();
    void end();
    /// Several steps as one; taken back from the last to the first.
    static Step joined(const QList<Step> &steps);
    static bool move(QList<Step> &from, QList<Step> &to);
    static quint64 turns;
    QList<Step> done, undone, group;
    int depth = 0;
    QString running;
    /// How far the change that still goes on went: what is dragged on moves the end of its step, and redo goes there.
    std::shared_ptr<void> reached;
    qint64 since = 0;
};

} // namespace amvon
