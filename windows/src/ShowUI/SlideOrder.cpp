#include "SlideOrder.h"
#include "Desk.h"
#include "Render/EmptySlide.h"
#include <QMap>
#include <algorithm>

namespace amvon {

void SlideOrder::addSlide(const QString &after)
{
    const auto *doc = slides->document();
    if (!doc) return;
    QString spot = beside(after);
    if (spot.isEmpty()) if (const auto *e = slides->entry(air->currentID())) spot = e->cueID();
    if (spot.isEmpty() && slides->count()) spot = slides->list().last().cueID();
    const auto *before = spot.isEmpty() ? nullptr : doc->content().cue(spot);
    const auto size = options->now().slideSize;
    auto cue = ProCue::blank(size);
    cue.setSlide(emptySlide(before ? before->slide() : std::nullopt, size));
    cue = copyOf(cue);
    slides->edit(QStringLiteral("Add slide"), [&](ProPresentation &p) { const auto s = order::spotAfter(p, spot); order::insertSlides(p, {cue}, s); });
    selection->selectCues({cue.id()});
}
void SlideOrder::remove(const Cues &ids)
{
    if (ids.isEmpty()) return;
    int first = 0;
    for (const auto &e : slides->list()) if (ids.contains(e.cueID())) { first = e.position; break; }
    slides->edit(ids.size() == 1 ? QStringLiteral("Delete slide") : QStringLiteral("Delete slides"), [&](ProPresentation &p) { order::deleteSlides(p, ids); });
    if (const int n = slides->count()) selection->select(slides->idAt(qMin(first, n - 1)));
}
void SlideOrder::duplicate(const Cues &ids)
{
    QStringList made;
    slides->edit(ids.size() == 1 ? QStringLiteral("Duplicate slide") : QStringLiteral("Duplicate slides"), [&](ProPresentation &p) { made = order::duplicateSlides(p, ids); });
    if (!made.isEmpty()) selection->selectCues(made);
}

// MARK: Clipboard
std::unique_ptr<QMimeData> SlideOrder::data(const Cues &ids) const
{
    const auto *doc = slides->document();
    const auto clip = doc ? SlideClip::of(QStringList(ids.begin(), ids.end()), doc->content()) : std::nullopt;
    return std::unique_ptr<QMimeData>(clip ? clip->mimeData() : nullptr);
}
void SlideOrder::copy(const Cues &ids) { if (auto m = data(ids)) desk::copy(m.release()); }
bool SlideOrder::canPaste() const { return slides->document() && SlideClip::isIn(desk::copied()); }
void SlideOrder::paste(const QString &after)
{
    const auto clip = SlideClip::read(desk::copied());
    if (!clip || !slides->document()) return;
    QString spot = beside(after);
    if (spot.isEmpty() && slides->count()) spot = slides->list().last().cueID();
    QStringList made;
    slides->edit(clip->count() == 1 ? QStringLiteral("Paste slide") : QStringLiteral("Paste slides"), [&](ProPresentation &p) { made = order::paste(p, *clip, spot); });
    if (!made.isEmpty()) selection->selectCues(made);
}

// MARK: Moving
void SlideOrder::drop(const Cues &ids, const SlideList::Mark &at, bool copying)
{
    const auto *doc = slides->document();
    const auto *aim = at.place == SlideList::Mark::Before || at.place == SlideList::Mark::After ? slides->entry(at.id) : nullptr;
    if (!doc || !aim) return;
    const SlideEntry t = *aim;
    const bool after = at.place == SlideList::Mark::After;
    QMap<int, QList<SlideEntry>> byGroup;
    Cues chosen;
    for (const auto &e : slides->list()) if (ids.contains(e.id)) { byGroup[e.group.occurrence].append(e); chosen.insert(e.cueID()); }
    const auto cues = order::ordered(doc->content(), chosen);
    if (cues.isEmpty()) return;
    const bool whole = !byGroup.contains(t.group.occurrence) && std::all_of(byGroup.begin(), byGroup.end(), [](const QList<SlideEntry> &g) { return g.size() == g.first().group.count; });
    const bool edge = after ? t.closesGroup() : t.opensGroup();
    if (whole && edge && !copying) {
        const auto runs = byGroup.keys();
        const int to = t.group.occurrence + (after ? 1 : 0);
        slides->edit(QStringLiteral("Move group"), [&](ProPresentation &p) {
            if (const auto *a = order::arrangement(p, doc->arrangement() ? doc->arrangement() : p.selectedArrangementID())) {
                // Entries that point at a group no longer in the file are not shown, so count only the others.
                const auto list = a->groupIDs();
                QList<int> real, from;
                for (int i = 0; i < list.size(); ++i) if (order::groupIndex(p, list[i]) >= 0) real.append(i);
                for (const int r : runs) if (r < real.size()) from.append(real[r]);
                order::changeArrangement(p, a->id(), [&](QStringList &l) { order::move(l, from, to < real.size() ? real[to] : int(l.size())); });
            } else {
                QStringList moving;
                for (const int r : runs) if (r < p.groups.size()) moving.append(p.groups[r].id());
                order::moveGroups(p, moving, to);
            }
        });
    } else if (copying) {
        const auto clip = SlideClip::of(cues, doc->content());
        if (!clip) return;
        QList<ProCue> made;
        for (const auto &c : clip->cues()) made.append(copyOf(c));
        slides->edit(QStringLiteral("Copy slides"), [&](ProPresentation &p) { order::insertSlides(p, made, {t.group.id, t.indexInGroup + (after ? 1 : 0)}); });
        QStringList fresh;
        for (const auto &c : made) fresh.append(c.id());
        selection->selectCues(fresh);
        return;
    } else {
        slides->edit(cues.size() == 1 ? QStringLiteral("Move slide") : QStringLiteral("Move slides"), [&](ProPresentation &p) {
            const int g = order::groupIndex(p, t.group.id);
            const int i = g < 0 ? -1 : int(p.groups[g].cueIDs().indexOf(t.cueID(), 0, Qt::CaseInsensitive));
            order::moveSlides(p, cues, {t.group.id, (i < 0 ? t.indexInGroup : i) + (after ? 1 : 0)});
        });
    }
    selection->selectCues(cues);
}

} // namespace amvon
