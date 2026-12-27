#pragma once
#include "Core/Feature.h"

namespace amvon {

/// Checks a theme slide against its screen and a song: which boxes nobody can see, and which slides do not fit. Safe on every thread.
namespace themefit {
/// `hidden`: part of the box that is off the screen, 0…1.
struct Outside { QString name; double hidden = 0; bool operator==(const Outside &) const = default; };
/// `excess`: how many times too high the text is.
struct Overflow { QString cue; int position = 0; QString group, box, words; double excess = 0; bool operator==(const Overflow &) const = default; };

QList<Outside> outside(const ProSlide &theme);
/// Slides whose text is cut off in the theme's boxes. Boxes outside the screen do not count: nobody sees them.
QList<Overflow> overflows(const ProSlide &theme, const QList<ProPresentation::Step> &song);
/// Boxes of a theme slide that cut long text instead of making it smaller.
QStringList boxesWithoutShrinking(const ProSlide &theme);
/// Lets the boxes of one theme slide make long text smaller. Keeps a copy of the theme file first and touches nothing else in it. Returns what went wrong, or nothing.
QString turnOnShrinking(const ThemeReference &ref, const Workspace &ws);
}

} // namespace amvon
