#pragma once
#include <QSet>
#include <QString>
#include <algorithm>
#include <functional>

namespace amvon {

/// The rows chosen in a list, by their keys, and the one a click with Shift reaches from. The same for slides and for the sidebar.
struct RowSelection {
    QSet<QString> ids;
    QString anchor;

    /// Just this row, or none.
    void select(const QString &id) { ids.clear(); if (!id.isEmpty()) ids.insert(id); anchor = id; }
    /// Several rows; a click with Shift then reaches from `from`.
    void select(const QSet<QString> &many, const QString &from) { ids = many; anchor = from; }
    /// A plain click takes one row, Ctrl adds or removes it, Shift reaches from the last one. True for a plain click, which also opens or shows.
    /// `rowOf` tells the place of a row or −1, `idAt` its key.
    bool click(const QString &id, Qt::KeyboardModifiers m, const std::function<int(const QString &)> &rowOf, const std::function<QString(int)> &idAt)
    {
        if (m & Qt::ControlModifier) { if (!ids.remove(id)) ids.insert(id); anchor = id; return false; }
        if (const int a = rowOf(anchor), b = rowOf(id); m & Qt::ShiftModifier && a >= 0 && b >= 0) { ids.clear(); for (int i = std::min(a, b); i <= std::max(a, b); ++i) ids.insert(idAt(i)); return false; }
        select(id);
        return true;
    }
    /// Rows that are gone, or out of sight, are not chosen either.
    void keep(const std::function<bool(const QString &)> &isThere)
    {
        ids.removeIf([&](const QString &id) { return !isThere(id); });
        if (!isThere(anchor)) anchor.clear();
    }
    /// When nothing but `was` is chosen, the choice goes along to `now`. Any other choice stays.
    void follow(const QString &was, const QString &now) { if (!was.isEmpty() && !now.isEmpty() && was != now && ids.size() == 1 && ids.contains(was)) select(now); }
    bool operator==(const RowSelection &) const = default;
};

} // namespace amvon
