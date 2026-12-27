#pragma once
#include "Interchange/DeckBuilder.h"

namespace amvon {

/// The slide behind the look of Bible verses: a box for the words and one for the reference, each with a style of its own.
namespace scripturelook {
enum class Part { Verse, Reference };
QString box(Part p);
/// Where both boxes stand.
enum class Place { Whole, Upper, Lower };
struct Frames { ProRect verse, reference; };
Frames frames(Place p, const ProSize &s);

/// What a new look starts with: the fonts, colours and place of the screen's style, so nothing jumps, only with the reference in a box of its own.
ProSlide standard(const ProSize &size, const std::optional<ProSlide> &style);
/// After the slide editor: both boxes must be there, and shapes are marked as part of the look, so they never double.
ProSlide repaired(const ProSlide &s);
/// Place among the elements, or -1.
qsizetype index(Part p, const ProSlide &s);

/// What decides how many words fit the box of the verse. Nothing: the letters get as small as they have to.
struct Room {
    double width = 0, height = 0, size = 0, least = 0, kern = 0;
    ProInsets margins;
    QString font;
    ParagraphStyle lines;
    ProElement::Capitalization capitals = ProElement::Capitalization::None;
    ProElement::LineTransform breaks = ProElement::LineTransform::None;
    bool operator==(const Room &) const = default;
};
std::optional<Room> room(const std::optional<ProSlide> &s);

void setText(ProElement &e, const QString &s);
/// Changes the style of all words of a box.
void change(ProElement &e, const std::function<void(TextStyle &)> &f);
void setFamily(ProElement &e, const QString &family);
void setSize(ProElement &e, double size);
void setTraits(ProElement &e, std::optional<bool> bold, std::optional<bool> italic);
void setShadow(ProElement &e, bool on);
}

} // namespace amvon
