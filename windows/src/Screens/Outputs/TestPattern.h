#pragma once
#include "ProFormat/Pro.h"
#include <QImage>

namespace amvon {

/// Pictures for setting up displays and projectors.
enum class TestPattern { Grid, Bars, Ramp, White, Black, Red, Green, Blue };
inline constexpr TestPattern allPatterns[] = {TestPattern::Grid, TestPattern::Bars, TestPattern::Ramp, TestPattern::White, TestPattern::Black, TestPattern::Red, TestPattern::Green, TestPattern::Blue};
QString title(TestPattern p);
/// `name`: of the screen, written into the grid. Works on any thread.
QImage picture(TestPattern p, const ProSize &size, const QString &name);

} // namespace amvon
