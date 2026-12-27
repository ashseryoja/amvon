#include "RunningOrder.h"

namespace amvon {

Cues keysOf(const QStringList &ids) { Cues r; for (const auto &i : ids) r.insert(keyOf(i)); return r; }
Cues keysOf(const Cues &ids) { Cues r; for (const auto &i : ids) r.insert(keyOf(i)); return r; }

namespace order {

using Parts = QHash<QString, QStringList>;

int groupIndex(const ProPresentation &p, const QString &id) { for (int i = 0; i < p.groups.size(); ++i) if (sameID(p.groups[i].id(), id)) return i; return -1; }
const ProGroup *groupOfCue(const ProPresentation &p, const QString &cue) { for (const auto &g : p.groups) if (g.cueIDs().contains(cue, Qt::CaseInsensitive)) return &g; return nullptr; }
const ProArrangement *arrangement(const ProPresentation &p, const std::optional<QString> &id) { if (id) for (const auto &a : p.arrangements) if (sameID(a.id(), *id)) return &a; return nullptr; }
QList<ProGroup> runningGroups(const ProPresentation &p, const std::optional<QString> &wanted)
{
    const auto *a = arrangement(p, wanted ? wanted : p.selectedArrangementID());
    if (!a) return p.groups;
    QHash<QString, const ProGroup *> byID;
    for (const auto &g : p.groups) if (const auto k = keyOf(g.id()); !byID.contains(k)) byID.insert(k, &g);
    QList<ProGroup> r;
    for (const auto &id : a->groupIDs()) if (const auto *g = byID.value(keyOf(id))) r.append(*g);
    return r;
}
QStringList ordered(const ProPresentation &p, const Cues &ids)
{
    const auto wanted = keysOf(ids);
    QStringList r;
    for (const auto &g : p.groups) for (const auto &c : g.cueIDs()) if (wanted.contains(keyOf(c))) r.append(c);
    return r;
}
void change(ProPresentation &p, const Cues &ids, const std::function<void(ProCue &)> &f)
{
    const auto wanted = keysOf(ids);
    for (qsizetype i = 0; i < p.cues.size(); ++i) if (wanted.contains(keyOf(std::as_const(p.cues)[i].id()))) f(p.cues[i]);
}

static void replaceInArrangements(ProPresentation &p, const Parts &map)
{
    for (auto &a : p.arrangements) {
        const auto old = a.groupIDs();
        QStringList now;
        // A group merged into its neighbour must not make that neighbour play twice in a row.
        for (const auto &id : old) {
            const auto parts = map.constFind(keyOf(id));
            if (parts == map.constEnd()) { now.append(id); continue; }
            for (const auto &x : *parts) if (now.isEmpty() || !sameID(now.last(), x)) now.append(x);
        }
        if (now != old) a.setGroupIDs(now);
    }
}
/// Groups that lost their last slide disappear, from arrangements too. Groups that were empty before stay.
static void dropEmptied(ProPresentation &p, const QList<ProGroup> &before, const QString &kept = {})
{
    Cues had;
    for (const auto &g : before) if (!g.cueIDs().isEmpty()) had.insert(keyOf(g.id()));
    Parts gone;
    for (const auto &g : std::as_const(p.groups)) if (const auto k = keyOf(g.id()); g.cueIDs().isEmpty() && had.contains(k) && k != keyOf(kept)) gone.insert(k, {});
    if (gone.isEmpty()) return;
    p.groups.removeIf([&](const ProGroup &g) { return gone.contains(keyOf(g.id())); });
    replaceInArrangements(p, gone);
}
static void takeOut(ProPresentation &p, const Cues &keys)
{
    for (qsizetype i = 0; i < p.groups.size(); ++i) {
        const auto list = std::as_const(p.groups)[i].cueIDs();
        QStringList left;
        for (const auto &c : list) if (!keys.contains(keyOf(c))) left.append(c);
        if (left.size() != list.size()) p.groups[i].setCueIDs(left);
    }
}
static void insertIDs(ProGroup &g, const QStringList &ids, int at) { auto l = g.cueIDs(); at = qBound(0, at, int(l.size())); g.setCueIDs(l.mid(0, at) + ids + l.mid(at)); }
static QStringList idsOf(const QList<ProCue> &l) { QStringList r; for (const auto &c : l) r.append(c.id()); return r; }

// MARK: Slides
void moveSlides(ProPresentation &p, const QStringList &ids, const Spot &to)
{
    const int g = groupIndex(p, to.group);
    if (g < 0 || ids.isEmpty()) return;
    const auto before = p.groups;
    const auto moving = keysOf(ids);
    const auto target = before[g].cueIDs();
    const int index = qBound(0, to.index, int(target.size()));
    int at = index;
    for (int i = 0; i < index; ++i) if (moving.contains(keyOf(target[i]))) --at;
    takeOut(p, moving);
    insertIDs(p.groups[g], ids, at);
    dropEmptied(p, before, to.group);
}
void insertSlides(ProPresentation &p, const QList<ProCue> &slides, const Spot &at)
{
    const int g = groupIndex(p, at.group);
    if (g < 0) return;
    p.cues.append(slides);
    insertIDs(p.groups[g], idsOf(slides), at.index);
}
void deleteSlides(ProPresentation &p, const Cues &ids)
{
    const auto gone = keysOf(ids);
    const auto before = p.groups;
    takeOut(p, gone);
    p.cues.removeIf([&](const ProCue &c) { return gone.contains(keyOf(c.id())); });
    dropEmptied(p, before);
}
QStringList duplicateSlides(ProPresentation &p, const Cues &ids)
{
    const auto wanted = keysOf(ids);
    QStringList made;
    for (auto &g : p.groups) {
        const auto list = g.cueIDs();
        int last = -1;
        QList<ProCue> copies;
        for (int i = 0; i < list.size(); ++i) if (wanted.contains(keyOf(list[i]))) { last = i; if (const auto *c = std::as_const(p).cue(list[i])) copies.append(copyOf(*c)); }
        if (last < 0) continue;
        p.cues.append(copies);
        insertIDs(g, idsOf(copies), last + 1);
        made += idsOf(copies);
    }
    return made;
}
Spot spotAfter(ProPresentation &p, const QString &cue)
{
    if (!cue.isEmpty()) if (const auto *g = groupOfCue(p, cue)) return {g->id(), int(g->cueIDs().indexOf(cue, 0, Qt::CaseInsensitive)) + 1};
    if (p.groups.isEmpty()) p.groups = {ProGroup(QStringLiteral("Verse 1"), ProColor(0.13, 0.55, 0.60))};
    return {p.groups.last().id(), int(p.groups.last().cueIDs().size())};
}
QStringList paste(ProPresentation &p, const SlideClip &clip, const QString &after)
{
    QStringList made;
    QList<ProCue> loose;
    QList<std::pair<ProGroup, QList<ProCue>>> whole;
    for (const auto &part : clip.parts) {
        QList<ProCue> cues;
        for (const auto &d : part.cues) if (const auto m = WireMessage::parse(d)) cues.append(copyOf(ProCue(*m)));
        const auto g = part.isWholeGroup || p.groups.isEmpty() ? WireMessage::parse(part.group) : std::nullopt;
        // Into an empty presentation, everything arrives as groups.
        if (g) whole.append({ProGroup(*g), cues}); else loose += cues;
    }
    const auto *near = after.isEmpty() ? nullptr : groupOfCue(p, after);
    const QString anchor = near ? near->id() : p.groups.isEmpty() ? QString() : p.groups.last().id();
    if (!loose.isEmpty()) { const auto s = spotAfter(p, after); insertSlides(p, loose, s); made += idsOf(loose); }
    int at = anchor.isEmpty() ? -1 : groupIndex(p, anchor);
    at = at < 0 ? int(p.groups.size()) : at + 1;
    for (auto &[g, cues] : whole) {
        g.setId(newProID());
        g.setCueIDs(idsOf(cues));
        p.cues.append(cues);
        p.groups.insert(at++, g);
        made += idsOf(cues);
    }
    return made;
}

// MARK: Groups
void assign(ProPresentation &p, const Cues &ids, const NamedColor &kind)
{
    const auto wanted = keysOf(ids);
    QList<ProGroup> out;
    Parts map;
    for (const auto &g : std::as_const(p.groups)) {
        const auto list = g.cueIDs();
        QList<std::pair<bool, QStringList>> runs;
        bool any = false;
        for (const auto &id : list) {
            const bool on = wanted.contains(keyOf(id));
            any |= on;
            if (!runs.isEmpty() && runs.last().first == on) runs.last().second.append(id); else runs.append({on, {id}});
        }
        if (!any) { out.append(g); continue; }
        QStringList parts;
        bool identityUsed = false;
        for (const auto &[on, cues] : std::as_const(runs)) {
            if (on) {
                if (!out.isEmpty() && out.last().name() == kind.name && out.last().color() && isNear(*out.last().color(), kind.color)) {
                    out.last().setCueIDs(out.last().cueIDs() + cues);
                    if (!parts.contains(out.last().id())) parts.append(out.last().id());
                    continue;
                }
                ProGroup n = runs.size() == 1 ? g : ProGroup(kind.name, kind.color);
                if (runs.size() == 1) identityUsed = true;
                restyle(n, kind);
                n.setCueIDs(cues);
                out.append(n);
            } else {
                ProGroup n = g;
                if (identityUsed) n.setId(newProID());
                identityUsed = true;
                n.setCueIDs(cues);
                out.append(n);
            }
            parts.append(out.last().id());
        }
        if (parts != QStringList{g.id()}) map.insert(keyOf(g.id()), parts);
    }
    p.groups = out;
    replaceInArrangements(p, map);
}
void changeGroup(ProPresentation &p, const QString &id, const std::function<void(ProGroup &)> &f) { if (const int i = groupIndex(p, id); i >= 0) f(p.groups[i]); }
void deleteGroup(ProPresentation &p, const QString &id)
{
    const int i = groupIndex(p, id);
    if (i < 0) return;
    const auto ids = keysOf(p.groups[i].cueIDs());
    p.groups.removeAt(i);
    p.cues.removeIf([&](const ProCue &c) { return ids.contains(keyOf(c.id())); });
    replaceInArrangements(p, {{keyOf(id), {}}});
}
QStringList duplicateGroup(ProPresentation &p, const QString &id)
{
    const int i = groupIndex(p, id);
    if (i < 0) return {};
    QList<ProCue> copies;
    for (const auto &c : p.groups[i].cueIDs()) if (const auto *x = std::as_const(p).cue(c)) copies.append(copyOf(*x));
    ProGroup g = p.groups[i];
    g.setId(newProID());
    g.setCueIDs(idsOf(copies));
    p.cues.append(copies);
    p.groups.insert(i + 1, g);
    return g.cueIDs();
}
void moveGroups(ProPresentation &p, const QStringList &ids, int index)
{
    const auto keys = keysOf(ids);
    int at = index;
    QList<ProGroup> moving;
    for (int i = 0; i < p.groups.size(); ++i) if (i < index && keys.contains(keyOf(p.groups[i].id()))) --at;
    for (const auto &id : ids) if (const int i = groupIndex(p, id); i >= 0) moving.append(p.groups[i]);
    p.groups.removeIf([&](const ProGroup &g) { return keys.contains(keyOf(g.id())); });
    at = qBound(0, at, int(p.groups.size()));
    p.groups = p.groups.mid(0, at) + moving + p.groups.mid(at);
}
void restyle(ProGroup &g, const NamedColor &k)
{
    if (g.name() != k.name) g.raw.edit({1}, [](WireMessage &m) { m.edit({5}, [](WireMessage &i) { i.setString(1, newProID()); }); m.remove(6); });
    g.setName(k.name);
    g.setColor(k.color);
    const auto code = k.key ? ProKey::code(*k.key) : std::nullopt;
    if (code) g.setHotKey(code); else if (g.hotKey()) g.setHotKey(std::nullopt);
}

// MARK: Arrangements
QString addArrangement(ProPresentation &p, const QString &name, const std::optional<QStringList> &groups)
{
    QStringList all;
    for (const auto &g : std::as_const(p.groups)) all.append(g.id());
    p.arrangements.append(ProArrangement(name, groups.value_or(all)));
    return p.arrangements.last().id();
}
static ProArrangement *find(ProPresentation &p, const QString &id) { for (auto &a : p.arrangements) if (sameID(a.id(), id)) return &a; return nullptr; }
void changeArrangement(ProPresentation &p, const QString &id, const std::function<void(QStringList &)> &f) { if (auto *a = find(p, id)) { auto l = a->groupIDs(); f(l); a->setGroupIDs(l); } }
void renameArrangement(ProPresentation &p, const QString &id, const QString &name) { if (auto *a = find(p, id)) a->setName(name); }
QString duplicateArrangement(ProPresentation &p, const QString &id, const QString &name)
{
    const auto *a = find(p, id);
    if (!a) return {};
    const ProArrangement copy(name, a->groupIDs());
    p.arrangements.insert(a - p.arrangements.constData() + 1, copy);
    return copy.id();
}
void deleteArrangement(ProPresentation &p, const QString &id)
{
    p.arrangements.removeIf([&](const ProArrangement &a) { return sameID(a.id(), id); });
    if (const auto s = p.selectedArrangementID(); s && sameID(*s, id)) p.setSelectedArrangementID(std::nullopt);
}

// MARK: Actions
void addAction(ProCue &c, const ProAction &a)
{
    auto list = c.actions();
    auto screens = [](const ProAction &x) { Cues r; for (const auto &s : x.stageAssignments()) r.insert(s.screenID); return r; };
    auto isAudio = [](const ProAction &x) { const auto m = x.media(); return m && m->content() == ProMedia::Content::Audio; };
    auto target = [](const ProAction &x) { const auto r = x.reference(); return r ? r->id : QString(); };
    auto same = [&](const ProAction &b) {
        if (a.typeCode() != b.typeCode()) return false;
        switch (a.typeCode()) {
        case ProAction::Look: return true;
        case ProAction::Media: return isAudio(a) == isAudio(b);
        case ProAction::Stage: return screens(a) == screens(b);
        case ProAction::Timer: case ProAction::Prop: case ProAction::Message: case ProAction::Macro: case ProAction::ClearGroup: return target(a) == target(b);
        case ProAction::Clear: return a.raw.message(26) == b.raw.message(26);
        default: return false;
        }
    };
    for (auto &b : list) if (same(b)) { b = a; c.setActions(list); return; }
    list.append(a);
    c.setActions(list);
}
bool isNear(const ProColor &a, const ProColor &b) { return qAbs(a.r - b.r) < 0.004 && qAbs(a.g - b.g) < 0.004 && qAbs(a.b - b.b) < 0.004 && qAbs(a.a - b.a) < 0.004; }

} // namespace order
} // namespace amvon
