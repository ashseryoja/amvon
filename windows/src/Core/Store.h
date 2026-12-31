#pragma once
#include "Json.h"
#include "Undo.h"
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QTimer>

namespace amvon {

class Workspace;

/// What all lists of settings have in common. Listen to `changed`.
class StoreBase : public QObject {
    Q_OBJECT
public:
    /// A file by itself, for tests and for what does not belong to a workspace.
    explicit StoreBase(const QString &path, QObject *parent = nullptr);
    /// Settings/`name`.json of the workspace, which saves it with its other lists and brings it back from a backup.
    StoreBase(Workspace &home, const QString &name, QObject *parent = nullptr);
    /// Writes at once if something is waiting to be written.
    void flush() { if (pending.isActive()) save(); }
    void save();
    const QString &path() const { return file; }
    /// The name of its file without the ending.
    QString name() const;
    /// Takes over a list from elsewhere, for example from a backup, and saves it. False when that is not a list.
    bool replace(const QByteArray &data);
signals:
    void changed();
    /// After `replace`, for owners that work with a copy of the list.
    void replaced();
    /// The file could not be read or written. `file`: where what was in it is kept, or nothing.
    void trouble(const QString &text, const QString &file);
protected:
    void load();
    void schedule() { pending.start(); emit changed(); }
    virtual QJsonArray encode() const = 0;
    /// Reads what can be read. `lost`: how many things had to be left out.
    virtual void decode(const QJsonArray &a, int &lost) = 0;
private:
    void tell(const QString &text, const QString &file);
    QString title() const;
    /// Keeps the file as it is beside itself. Where that fails nothing may be written.
    QString setAside(const QByteArray &data);
    QString file;
    QTimer pending;
    /// `locked`: the file is there but could not be read and not even be copied, so saving would destroy it.
    bool failing = false, locked = false;
};

/// A list saved as one JSON file. Writes are atomic and wait for a pause; what cannot be read is set aside, never overwritten.
template<class T> class Store final : public StoreBase {
public:
    explicit Store(const QString &path, QList<T> defaults = {}, QObject *parent = nullptr) : StoreBase(path, parent), list(std::move(defaults)) { load(); }
    Store(Workspace &home, const QString &name, QList<T> defaults = {}, QObject *parent = nullptr) : StoreBase(home, name, parent), list(std::move(defaults)) { load(); }
    const QList<T> &items() const { return list; }
    void set(const QList<T> &l) { if (l == list) return; list = l; schedule(); }
    /// `store.edit([&](auto &l) { l.append(x); })`
    template<class F> void edit(F change) { QList<T> l = list; change(l); set(l); }
    /// The entry with this identifier. The pointer lives until the list changes.
    template<class ID> const T *find(const ID &id) const { for (const auto &x : list) if (x.id == id) return &x; return nullptr; }
    template<class ID> qsizetype indexOf(const ID &id) const { for (qsizetype i = 0; i < list.size(); ++i) if (list[i].id == id) return i; return -1; }
    /// Changes one entry; nothing happens when it is not there.
    template<class ID, class F> bool editItem(const ID &id, F change) { const auto i = indexOf(id); if (i < 0) return false; edit([&](QList<T> &l) { change(l[i]); }); return true; }

    // MARK: Undo
    /// The same as one step of undo. It takes back exactly this change, even if the list went on changing meanwhile.
    /// `key`: changes with the same one that follow each other at once, while something is dragged or typed, are one step.
    template<class F> void edit(const QString &title, UndoHub &undo, F change, const QString &key = {})
    {
        const auto old = list;
        const QString whole = key.isEmpty() ? key : name() + u'/' + key;
        const bool more = !whole.isEmpty() && undo.goesOn(whole);
        edit(change);
        if (more || list == old) return;
        undo.add(takeBack(old, list, title));
        if (!whole.isEmpty()) undo.began(whole);
    }
    template<class ID, class F> bool editItem(const ID &id, const QString &title, UndoHub &undo, F change, const QString &key = {})
    {
        const auto i = indexOf(id);
        if (i < 0) return false;
        edit(title, undo, [&](QList<T> &l) { change(l[i]); }, key.isEmpty() ? key : text(id) + key);
        return true;
    }
protected:
    QJsonArray encode() const override { return json::write(list).toArray(); }
    void decode(const QJsonArray &a, int &lost) override { json::Careful careful(lost); QList<T> l; json::read(QJsonValue(a), l); list = std::move(l); }
private:
    UndoHub::Step takeBack(const QList<T> &old, const QList<T> &made, const QString &title)
    {
        return {title, [self = QPointer(this), old, made, title] {
            if (!self) return UndoHub::Step{title, [] { return UndoHub::Step(); }};
            const auto before = self->list;
            self->set(without(before, old, made));
            return self->takeBack(before, self->list, title);
        }};
    }
    /// `now` without what turned `old` into `made`.
    static QList<T> without(QList<T> now, const QList<T> &old, const QList<T> &made)
    {
        const auto at = [](const QList<T> &l, const T &x) { for (qsizetype i = 0; i < l.size(); ++i) if (l[i].id == x.id) return i; return qsizetype(-1); };
        now.removeIf([&](const T &x) { return at(made, x) >= 0 && at(old, x) < 0; });
        for (qsizetype i = 0; i < old.size(); ++i) {
            const auto m = at(made, old[i]);
            if (const auto k = at(now, old[i]); k >= 0) { if (m < 0 || !(made[m] == old[i])) now[k] = old[i]; }
            else if (m < 0) { // it was taken out: back behind the neighbour it had
                qsizetype place = 0;
                for (qsizetype p = i - 1; p >= 0; --p) if (const auto q = at(now, old[p]); q >= 0) { place = q + 1; break; }
                now.insert(place, old[i]);
            }
        }
        // It was only moved, and nothing else came or went since: back into the old order.
        const auto sameOrder = [&] { if (old.size() != made.size()) return false; for (qsizetype i = 0; i < old.size(); ++i) if (!(old[i].id == made[i].id)) return false; return true; };
        const auto sameSet = [&](const QList<T> &l) { return l.size() == old.size() && std::all_of(l.begin(), l.end(), [&](const T &x) { return at(old, x) >= 0; }); };
        if (!sameOrder() && sameSet(made) && sameSet(now)) std::stable_sort(now.begin(), now.end(), [&](const T &a, const T &b) { return at(old, a) < at(old, b); });
        return now;
    }
    QList<T> list;
};

} // namespace amvon
