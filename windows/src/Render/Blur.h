#pragma once
#include <QImage>
#include <QList>

// Soft edges for shadows, feathered shapes and the backs of fitted pictures.

namespace amvon::blur {

/// One number per pixel, 0…255.
struct Plane {
    int width = 0, height = 0;
    QList<float> values;
    Plane(int w = 0, int h = 0) : width(w), height(h), values(qsizetype(w) * h, 0.0f) {}
    /// How solid a picture is.
    static Plane alpha(const QImage &image);
    /// Made smaller by a whole number, with `more` empty pixels of the small picture around it.
    Plane reduced(int by, int more) const;
    /// A picture of one colour, as solid as the plane says.
    QImage tinted(const QColor &c) const;
};
/// A bell curve of this width. Outside of the picture there is nothing.
void gauss(Plane &p, double sigma);
/// A tent: two boxes of `size` pixels. Outside is nothing, or what is at the edge.
void tent(Plane &p, int size, bool extendsEdge);
/// A few pixels drawn large without steps.
QImage smooth(const QImage &small, const QSize &size);

} // namespace amvon::blur
