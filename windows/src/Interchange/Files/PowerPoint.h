#pragma once
#include "Interchange/DeckBuilder.h"
#include "Interchange/Settings.h"
#include "Interchange/Work.h"
#include <QStringList>

namespace amvon {

/// Reads `.pptx` directly: text, pictures, positions, notes and hidden slides. Animations, charts and SmartArt have no counterpart and are counted.
namespace powerpoint {
struct Result { ProPresentation presentation; QStringList notes; };
/// Pictures go into a folder of their own below `mediaFolder`.
Result read(const QString &path, SlideMode mode, const DeckBuilder &builder, const QString &mediaFolder, const StopSign &sign = {}, const ProgressReport &progress = {});
}

} // namespace amvon
