#pragma once
#include "ProFormat/Pro.h"

namespace amvon {

/// The font of a new text: Helvetica Neue as on the Mac, or Arial where that is not installed. Both computers have Arial.
QString newTextFont();
/// A box of white words with the shadow and margins a new one has everywhere in the app, as the Mac app and ProPresenter make it.
ProElement makeText(const QString &words, const ProRect &frame, const QString &name, double size = 42);
/// The same box without its words. What is typed into it looks as they did.
ProElement emptied(const ProElement &e);
/// What a new slide starts with: the boxes of its neighbour, empty, on the same background, so that both look alike.
/// With no box of text beside it, it gets one, and words can be typed at once.
/// Its identifiers are still those of the neighbour: `copyOf` a cue that holds it, or whatever else gives a copy its own.
ProSlide emptySlide(const std::optional<ProSlide> &beside, const ProSize &size);

} // namespace amvon
