#pragma once
#include "Core/Models.h"
#include "Core/SlideActions.h"
#include "Render/SlideRenderer.h"
#include <QSet>

// Changes to the running order of a presentation. Plain functions on the file model, so they can be undone and tested.

namespace amvon {

/// Where slides go: into a group, before the slide now at `index`.
struct Spot { QString group; int index = 0; bool operator==(const Spot &) const = default; };
using Cues = QSet<QString>;

/// Identifiers are compared without case: programs disagree about it.
inline QString keyOf(const QString &id) { return id.toUpper(); }
Cues keysOf(const QStringList &ids);
Cues keysOf(const Cues &ids);

namespace order {
int groupIndex(const ProPresentation &p, const QString &id);
const ProGroup *groupOfCue(const ProPresentation &p, const QString &cue);
const ProArrangement *arrangement(const ProPresentation &p, const std::optional<QString> &id);
/// Groups in the order they are shown, repeats included. Flattened it equals `sequence(arrangement)`.
QList<ProGroup> runningGroups(const ProPresentation &p, const std::optional<QString> &arrangement);
/// Cue identifiers in group order, each once.
QStringList ordered(const ProPresentation &p, const Cues &ids);
void change(ProPresentation &p, const Cues &ids, const std::function<void(ProCue &)> &f);

// Slides
void moveSlides(ProPresentation &p, const QStringList &ids, const Spot &to);
void insertSlides(ProPresentation &p, const QList<ProCue> &slides, const Spot &at);
void deleteSlides(ProPresentation &p, const Cues &ids);
/// Copies stand together behind the last selected slide of each group. Returns their identifiers.
QStringList duplicateSlides(ProPresentation &p, const Cues &ids);
/// The place right behind a slide, or the end of the presentation. Makes a group when there is none.
Spot spotAfter(ProPresentation &p, const QString &cue);
/// Loose slides join the group of `after`; complete groups come in as groups of their own behind it. Returns the new slides.
QStringList paste(ProPresentation &p, const SlideClip &clip, const QString &after);

// Groups
/// Puts slides into a group called `kind.name`. What surrounds them keeps its group; a group cut in two keeps playing in full in every arrangement.
void assign(ProPresentation &p, const Cues &ids, const NamedColor &kind);
void changeGroup(ProPresentation &p, const QString &id, const std::function<void(ProGroup &)> &f);
void deleteGroup(ProPresentation &p, const QString &id);
/// The copy has slides of its own and follows the original.
QStringList duplicateGroup(ProPresentation &p, const QString &id);
/// Moves whole groups in group order so that they stand before the group now at `index`.
void moveGroups(ProPresentation &p, const QStringList &ids, int index);
/// Takes over name, colour and key. The link to ProPresenter's own list of groups is cut, because it would bring the old name back.
void restyle(ProGroup &g, const NamedColor &kind);

// Arrangements
QString addArrangement(ProPresentation &p, const QString &name, const std::optional<QStringList> &groups = {});
void changeArrangement(ProPresentation &p, const QString &id, const std::function<void(QStringList &)> &f);
void renameArrangement(ProPresentation &p, const QString &id, const QString &name);
QString duplicateArrangement(ProPresentation &p, const QString &id, const QString &name);
void deleteArrangement(ProPresentation &p, const QString &id);

/// Adds an action to a slide. Kinds that make sense once per slide replace the earlier one.
void addAction(ProCue &c, const ProAction &a);
/// The same colour, give or take what is lost when a file stores it.
bool isNear(const ProColor &a, const ProColor &b);

/// Moves elements so that they stand before the one now at `target`.
template<class T> void move(QList<T> &list, const QList<int> &from, int target)
{
    QList<T> moving, rest;
    int at = target;
    for (int i = 0; i < list.size(); ++i) { if (from.contains(i)) { moving.append(list[i]); if (i < target) --at; } else rest.append(list[i]); }
    at = qBound(0, at, int(rest.size()));
    list = rest.mid(0, at) + moving + rest.mid(at);
}
} // namespace order
} // namespace amvon
