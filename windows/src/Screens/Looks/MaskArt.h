#pragma once
#include "Core/Feature.h"
#include "Render/ElementStyle.h"

namespace amvon {

/// Building blocks of masks. A mask is a slide drawn over everything, usually black shapes.
namespace maskart {
enum class Shape { Rectangle, Rounded, Ellipse, Triangle };
inline constexpr Shape allShapes[] = {Shape::Rectangle, Shape::Rounded, Shape::Ellipse, Shape::Triangle};
QString title(Shape s);
QString symbol(Shape s);
ProShape outline(Shape s);

ProSlide slide(const MaskSpec &m);
ProSlide empty(const ProSize &size);
/// A black shape.
ProElement cover(Shape s, const ProRect &frame);
/// Black everywhere except inside the shape. The box of the object is the opening, so it moves and resizes like any other.
ProElement opening(Shape s, const ProRect &frame, const ProSize &canvas);
/// The shape of the opening, if the object is one.
std::optional<Shape> openingShape(const ProElement &e);
/// Which shape a cover has.
std::optional<Shape> coverShape(const ProElement &e);
/// Gives a cover or an opening another shape.
void reshape(ProElement &e, Shape s, const ProSize &canvas);
/// One line around the canvas and, against it, around the hole. It is worked out again after each resize.
void fitOpening(ProElement &e, const ProSize &canvas);
void resize(ProElement &e, const ProRect &f, const ProSize &canvas);
/// A picture with transparent parts, as large as fits. Nothing when the file is not a picture.
std::optional<ProElement> picture(const QString &path, const ProSize &canvas);

struct Starter { QString name; QList<ProElement> parts; };
/// Ready-made masks for a screen of this size.
QList<Starter> starters(const ProSize &size);
}

} // namespace amvon
