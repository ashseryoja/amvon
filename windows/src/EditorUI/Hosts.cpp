#include "Hosts.h"

namespace amvon::editor {

QStringList EditorHost::paste(const SlideClip &clip, const QString &after)
{
    QStringList made;
    for (const auto &c : clip.cues()) if (const auto s = c.slide()) if (const QString n = insert(s, made.isEmpty() ? after : made.last(), QStringLiteral("Paste slide")); !n.isEmpty()) made.append(n);
    return made;
}

// MARK: Presentation
DocumentHost::DocumentHost(PresentationDocument *d, QObject *parent) : EditorHost(parent), doc(d) { connect(d, &PresentationDocument::contentChanged, this, &EditorHost::changed); }
QList<HostSlide> DocumentHost::slides() const
{
    QList<HostSlide> out;
    if (!doc) return out;
    for (const auto &[g, c] : doc->content().sequence(QString())) if (const auto s = c.slide()) { const auto l = c.label(); out.append({c.id(), l ? l->text : QString(), *s, g.name(), g.id(), g.color(), c.isEnabled()}); }
    return out;
}
std::optional<ProSlide> DocumentHost::slide(const QString &id) const
{
    const auto *c = doc ? doc->content().cue(id) : nullptr;
    return c ? c->slide() : std::nullopt;
}
void DocumentHost::replace(const QString &id, const ProSlide &slide, const QString &action)
{
    if (doc) doc->edit(action, [&](ProPresentation &p) { if (auto *c = p.cue(id)) c->setSlide(slide); });
}
QString DocumentHost::insert(const std::optional<ProSlide> &slide, const QString &after, const QString &action)
{
    if (!doc) return {};
    ProSize size;
    if (slide) size = slide->size(); else if (const auto &l = doc->content().cues; !l.isEmpty()) if (const auto s = l.first().slide()) size = s->size();
    auto cue = ProCue::blank(size);
    if (slide) cue.setSlide(withNewIdentity(*slide));
    add({cue}, after, action);
    return cue.id();
}
QStringList DocumentHost::paste(const SlideClip &clip, const QString &after)
{
    QList<ProCue> made;
    QStringList ids;
    for (const auto &c : clip.cues()) { made.append(copyOf(c)); ids.append(made.last().id()); }
    if (!made.isEmpty()) add(made, after, made.size() == 1 ? QStringLiteral("Paste slide") : QStringLiteral("Paste slides"));
    return ids;
}
void DocumentHost::add(const QList<ProCue> &cues, const QString &after, const QString &action)
{
    if (!doc) return;
    doc->edit(action, [&](ProPresentation &p) {
        if (p.groups.isEmpty()) p.groups.append(ProGroup(QStringLiteral("Verse 1"), ProColor(0.13, 0.55, 0.60)));
        QStringList ids;
        for (const auto &c : cues) ids.append(c.id());
        p.cues += cues;
        for (auto &g : p.groups) {
            auto l = g.cueIDs();
            const auto at = after.isEmpty() ? -1 : l.indexOf(after);
            if (at < 0) continue;
            for (qsizetype i = 0; i < ids.size(); ++i) l.insert(at + 1 + i, ids[i]);
            g.setCueIDs(l);
            return;
        }
        p.groups.last().setCueIDs(p.groups.last().cueIDs() + ids);
    });
}
void DocumentHost::remove(const QStringList &ids)
{
    if (!doc) return;
    doc->edit(ids.size() == 1 ? QStringLiteral("Delete slide") : QStringLiteral("Delete slides"), [&](ProPresentation &p) {
        p.cues.removeIf([&](const ProCue &c) { return ids.contains(c.id()); });
        for (auto &g : p.groups) { auto l = g.cueIDs(); if (l.removeIf([&](const QString &c) { return ids.contains(c); })) g.setCueIDs(l); }
    });
}

// MARK: One slide
void SingleHost::replace(const QString &, const ProSlide &slide, const QString &action)
{
    if (slide == content) return;
    history.add(action, content);
    put(slide);
}

// MARK: Copies
ProElement withNewIdentity(const ProElement &from, QHash<QString, QString> *builds)
{
    ProElement e = from;
    e.setId(newProID());
    const auto renew = [&](std::optional<ProBuild> b) { const QString n = newProID(); if (builds) builds->insert(b->id, n); b->id = n; return b; };
    if (const auto b = buildIn(e)) setBuildIn(e, renew(b));
    if (const auto b = buildOut(e)) setBuildOut(e, renew(b));
    return e;
}
ProSlide withNewIdentity(const ProSlide &from)
{
    ProSlide s = from;
    s.setId(newProID());
    QHash<QString, QString> builds, ids;
    auto list = s.elements();
    for (auto &e : list) { const QString old = e.id(); e = withNewIdentity(e, &builds); ids.insert(old, e.id()); }
    // Conditions that look at another object on the slide follow the copy.
    for (auto &e : list) if (auto v = visibility(e)) {
        bool any = false;
        for (auto &c : v->conditions) if (c.kind == ProVisibility::Condition::Kind::Element && ids.contains(c.id)) { c.id = ids.value(c.id); any = true; }
        if (any) setVisibility(e, v);
    }
    s.setElements(list);
    if (auto order = buildOrder(s); !order.isEmpty()) { for (auto &id : order) id = builds.value(id, id); setBuildOrder(s, order); }
    return s;
}
std::optional<ProElement> element(const ProSlide &s, const QString &id)
{
    for (const auto &e : s.elements()) if (e.id() == id) return e;
    return std::nullopt;
}
void editElement(ProSlide &s, const QString &id, const std::function<void(ProElement &)> &change)
{
    auto list = s.elements();
    for (auto &e : list) if (e.id() == id) { change(e); s.setElements(list); return; }
}

} // namespace amvon::editor
