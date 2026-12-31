#pragma once
#include "Store.h"
#include "Words.h"

namespace amvon {

/// What is chosen once an entry is gone: the one behind it, or else the one before.
template<class T, class ID> std::optional<ID> neighbour(const QList<T> &l, const ID &id)
{
    for (qsizetype i = 0; i < l.size(); ++i) if (l[i].id == id) return i + 1 < l.size() ? std::optional(l[i + 1].id) : i > 0 ? std::optional(l[i - 1].id) : std::nullopt;
    return std::nullopt;
}

/// A list as a window changes it: the same actions for every list of things with `id` and `name`, and each of them can be taken back in that window.
template<class T> class EditedList {
public:
    using ID = decltype(T::id);
    using Among = std::function<bool(const T &)>;
    /// `noun`: what one item is called in the menu, such as “mask”. `keepsOne`: the last one cannot be deleted.
    EditedList(Store<T> &store, const QString &noun, UndoHub &undo, bool keepsOne = false) : store(store), undo(undo), noun(noun), keepsOne(keepsOne) {}
    Store<T> &store;
    UndoHub &undo;
    const QString noun;
    const bool keepsOne;
    const QList<T> &items() const { return store.items(); }
    const T *find(const ID &id) const { return store.find(id); }

    /// `name`, or with a number when another item has it. What goes without a name stays so.
    QString free(const QString &name) const { QStringList l; for (const auto &x : items()) l.append(x.name); return name.isEmpty() ? name : freeName(name, l); }
    /// Behind `other`, or last. Answers with its identifier.
    ID add(T item, const std::optional<ID> &after = std::nullopt)
    {
        item.name = free(item.name);
        step(QStringLiteral("Add"), [&](QList<T> &l) { const auto i = after ? indexOf(l, *after) : -1; l.insert(i < 0 ? l.size() : i + 1, item); });
        return item.id;
    }
    /// The copy stands behind the original. `change`: what is different about it besides its name.
    std::optional<ID> duplicate(const ID &id, const std::function<void(T &)> &change = {})
    {
        const auto *old = find(id);
        if (!old) return std::nullopt;
        T copy = *old;
        copy.id = T().id;
        copy.name = copy.name.isEmpty() ? copy.name : free(copy.name + QStringLiteral(" copy"));
        if (change) change(copy);
        step(QStringLiteral("Duplicate"), [&](QList<T> &l) { l.insert(indexOf(l, id) + 1, copy); });
        return copy.id;
    }
    bool canDelete() const { return items().size() > (keepsOne ? 1 : 0); }
    void remove(const ID &id) { if (canDelete()) step(QStringLiteral("Delete"), [&](QList<T> &l) { l.removeIf([&](const T &x) { return x.id == id; }); }); }
    /// In front of another, or to the end.
    void moveBefore(const ID &id, const std::optional<ID> &other)
    {
        if (other == id) return;
        step(QStringLiteral("Move"), [&](QList<T> &l) {
            const auto from = indexOf(l, id);
            if (from < 0) return;
            const T item = l.takeAt(from);
            const auto to = other ? indexOf(l, *other) : -1;
            l.insert(to < 0 ? l.size() : to, item);
        });
    }
    /// Up or down among those that are shown together.
    void move(const ID &id, int by, const Among &among = {})
    {
        step(QStringLiteral("Move"), [&](QList<T> &l) {
            QList<qsizetype> peers;
            for (qsizetype i = 0; i < l.size(); ++i) if (!among || among(l[i])) peers.append(i);
            const auto p = peers.indexOf(indexOf(l, id)), to = p + by;
            if (p >= 0 && to >= 0 && to < peers.size()) l.swapItemsAt(peers[p], peers[to]);
        });
    }
    /// An empty name is refused.
    void rename(const ID &id, const QString &name)
    {
        const QString n = name.trimmed();
        if (!n.isEmpty()) step(QStringLiteral("Rename"), [&](QList<T> &l) { if (const auto i = indexOf(l, id); i >= 0) l[i].name = n; });
    }
    /// `what`: the thing that is dragged or typed, whose changes are one step of undo while they follow each other at once. Without it the change is a step by itself.
    void change(const ID &id, const std::function<void(T &)> &f, const QString &what = {})
    {
        const auto run = [&] { store.editItem(id, QStringLiteral("Change ") + noun, undo, f, what); };
        if (what.isEmpty()) undo.step(run); else run();
    }
private:
    static qsizetype indexOf(const QList<T> &l, const ID &id) { for (qsizetype i = 0; i < l.size(); ++i) if (l[i].id == id) return i; return -1; }
    template<class F> void step(const QString &verb, F f) { undo.step([&] { store.edit(verb + u' ' + noun, undo, f); }); }
};

} // namespace amvon
