#pragma once
#include <QList>
#include <QSet>
#include <QUuid>
#include <algorithm>
#include <optional>

namespace amvon {

/// Which cues are chosen. Clicks with Ctrl and Shift and the arrow keys work on it the same way on the strip and in the list.
class CueChoice {
public:
    using All = QList<QUuid>;
    const QSet<QUuid> &ids() const { return chosen; }
    bool contains(const QUuid &id) const { return chosen.contains(id); }
    bool isEmpty() const { return chosen.isEmpty(); }
    qsizetype count() const { return chosen.size(); }
    /// The one a list scrolls to.
    const std::optional<QUuid> &shown() const { return head; }

    void clear() { *this = {}; }
    void choose(const QUuid &id) { chosen = {id}; anchor = head = id; }
    void toggle(const QUuid &id) { if (!chosen.remove(id)) chosen.insert(id); anchor = head = id; }
    /// Everything between the first one chosen and this one.
    void extend(const QUuid &to, const All &all)
    {
        const auto a = anchor ? all.indexOf(*anchor) : -1, b = all.indexOf(to);
        if (a < 0 || b < 0) { choose(to); return; }
        chosen.clear();
        for (auto i = std::min(a, b); i <= std::max(a, b); ++i) chosen.insert(all[i]);
        head = to;
    }
    void chooseAll(const All &all) { if (all.isEmpty()) { clear(); return; } chosen = QSet<QUuid>(all.begin(), all.end()); anchor = all.first(); head = all.last(); }
    /// The arrow keys. With nothing chosen they begin at the end they come from.
    void step(int by, bool extends, const All &all)
    {
        if (all.isEmpty()) return;
        const auto from = head ? all.indexOf(*head) : -1;
        const auto next = all[from < 0 ? (by > 0 ? 0 : all.size() - 1) : std::clamp<qsizetype>(from + by, 0, all.size() - 1)];
        if (extends) extend(next, all); else choose(next);
    }
    /// Cues that are gone are not chosen either.
    void keep(const All &all)
    {
        chosen.removeIf([&](const QUuid &id) { return !all.contains(id); });
        if (anchor && !all.contains(*anchor)) anchor.reset();
        if (head && !all.contains(*head)) head.reset();
    }
    bool operator==(const CueChoice &) const = default;
private:
    QSet<QUuid> chosen;
    /// Where a range began, and where it is now.
    std::optional<QUuid> anchor, head;
};

} // namespace amvon
