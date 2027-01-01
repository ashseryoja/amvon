#include "SlideChanges.h"
#include "Core/Desktop.h"
#include "Core/Words.h"
#include "Render/ElementStyle.h"
#include <algorithm>

namespace amvon {

SlideChanges::SlideChanges(AppContext *c, SlideList *s, SlideSelection *chosen, Questions *q, QObject *parent) : QObject(parent), context(c), slides(s), selection(chosen), questions(q) { connect(s, &SlideList::changed, this, &SlideChanges::changed); }

void SlideChanges::setEnabled(bool on, const Cues &ids) { slides->edit(on ? QStringLiteral("Enable slides") : QStringLiteral("Disable slides"), [&](ProPresentation &p) { order::change(p, ids, [on](ProCue &c) { c.setEnabled(on); }); }); }
void SlideChanges::toggleEnabled(const Cues &ids)
{
    const auto &l = slides->list();
    setEnabled(std::none_of(l.begin(), l.end(), [&](const SlideEntry &e) { return ids.contains(e.cueID()) && e.info->isEnabled; }), ids);
}
void SlideChanges::setLabel(const std::optional<ProLabel> &l, const Cues &ids) { slides->edit(QStringLiteral("Change label"), [&](ProPresentation &p) { order::change(p, ids, [&](ProCue &c) { c.setLabel(l); }); }); }
void SlideChanges::setHotKey(std::optional<int> k, const Cues &ids) { slides->edit(QStringLiteral("Change hot key"), [&](ProPresentation &p) { order::change(p, ids, [&](ProCue &c) { c.setHotKey(k); }); }); }
void SlideChanges::setTransition(const std::optional<Transition> &t, const Cues &ids)
{
    slides->edit(QStringLiteral("Change transition"), [&](ProPresentation &p) { order::change(p, ids, [&](ProCue &c) { if (auto s = c.slide()) { amvon::setTransition(*s, t); c.setSlide(s); } }); });
}

// MARK: Groups
void SlideChanges::assign(const Cues &ids, const NamedColor &kind)
{
    if (!slides->document()) return;
    const auto all = order::ordered(slides->document()->content(), ids);
    slides->edit(QStringLiteral("Change group"), [&](ProPresentation &p) { order::assign(p, ids, kind); });
    selection->selectCues(all);
}
Cues SlideChanges::following(const QString &id) const
{
    Cues r;
    const auto *e = slides->entry(id);
    const bool all = !slides->arrangement();
    const auto &l = slides->list();
    if (e) for (int i = e->position; i < l.size(); ++i) if (all || l[i].group.occurrence == e->group.occurrence) r.insert(l[i].cueID());
    return r;
}
void SlideChanges::assignFrom(const QString &id, const NamedColor &kind)
{
    const auto *e = slides->entry(id);
    if (!e) return;
    const QString cue = e->cueID();
    const auto ids = following(id);
    slides->edit(QStringLiteral("Change group"), [&](ProPresentation &p) { order::assign(p, ids, kind); });
    selection->selectCues({cue});
}

// MARK: Auto-advance
void SlideChanges::setAdvance(std::optional<double> seconds, const std::optional<Cues> &ids, bool loop)
{
    QString last;
    for (const auto &e : slides->list()) if (e.info->isEnabled) last = e.cueID();
    slides->edit(QStringLiteral("Change auto-advance"), [&](ProPresentation &p) {
        Cues all;
        if (ids) all = *ids; else for (const auto &c : std::as_const(p.cues)) all.insert(c.id());
        order::change(p, all, [&](ProCue &c) { c.setAdvance(seconds ? std::optional(ProAdvance{ProAdvance::Target::Next, *seconds}) : std::nullopt); });
        if (seconds && loop && !last.isEmpty() && (!ids || ids->contains(last))) order::change(p, {last}, [&](ProCue &c) { c.setAdvance(ProAdvance{ProAdvance::Target::First, *seconds}); });
    });
}
QString SlideChanges::advanceSummary() const
{
    QSet<double> all;
    for (const auto &e : slides->list()) all.insert(e.info->advance ? e.info->advance->seconds : 0);
    if (all.isEmpty() || (all.size() == 1 && all.contains(0))) return QStringLiteral("Manual");
    return all.size() == 1 ? QStringLiteral("Every %1 s").arg(numbers::text(*all.constBegin(), 1)) : QStringLiteral("Some slides");
}
QVariantMap SlideChanges::advanceStart() const
{
    const auto &asked = questions->sheet().slides;
    const auto &l = slides->list();
    std::optional<ProAdvance> first, any;
    for (const auto &e : l) { if (!e.info->advance) { if (!first && asked.contains(e.cueID())) break; continue; } if (!any) any = e.info->advance; if (asked.contains(e.cueID())) { first = e.info->advance; break; } }
    if (!any) for (const auto &e : l) if (e.info->advance) { any = e.info->advance; break; }
    const bool loop = !l.isEmpty() && l.last().info->advance && l.last().info->advance->target == ProAdvance::Target::First;
    return {{QStringLiteral("seconds"), first ? first->seconds : any ? any->seconds : 5.0}, {QStringLiteral("loop"), loop}, {QStringLiteral("count"), int(asked.size())}};
}
void SlideChanges::applyAdvance(double seconds, bool all, bool loop, bool off)
{
    const Cues asked = questions->sheet().slides;
    questions->dismiss();
    setAdvance(off ? std::nullopt : std::optional(seconds), all || asked.isEmpty() ? std::nullopt : std::optional(asked), !off && loop);
}

// MARK: Actions
void SlideChanges::add(const QList<ProAction> &list, const Cues &ids) { if (!list.isEmpty()) slides->edit(QStringLiteral("Add action"), [&](ProPresentation &p) { order::change(p, ids, [&](ProCue &c) { for (const auto &a : list) order::addAction(c, a); }); }); }
void SlideChanges::add(const Command &command, const Cues &ids) { if (const auto a = actions::action(command, *context->workspace())) add(QList<ProAction>{*a}, ids); else desktop::beep(); }
void SlideChanges::removeAction(const QString &id, const QString &cue) { slides->edit(QStringLiteral("Remove action"), [&](ProPresentation &p) { order::change(p, {cue}, [&](ProCue &c) { auto l = c.actions(); l.removeIf([&](const ProAction &a) { return a.id() == id; }); c.setActions(l); }); }); }
void SlideChanges::removeActions(const Cues &ids) { slides->edit(QStringLiteral("Remove actions"), [&](ProPresentation &p) { order::change(p, ids, [](ProCue &c) { auto l = c.actions(); l.removeIf([](const ProAction &a) { return !a.is(ProAction::Slide) && !a.is(ProAction::SlideDestination); }); c.setActions(l); }); }); }
void SlideChanges::toggleAction(const QString &id, const QString &cue) { slides->edit(QStringLiteral("Switch action"), [&](ProPresentation &p) { order::change(p, {cue}, [&](ProCue &c) { auto l = c.actions(); for (auto &a : l) if (a.id() == id) a.setEnabled(!a.isEnabled()); c.setActions(l); }); }); }

} // namespace amvon
