#include "Blur.h"
#include <QColor>
#include <array>
#include <cmath>

namespace amvon::blur {

Plane Plane::alpha(const QImage &image)
{
    const QImage i = image.format() == QImage::Format_ARGB32_Premultiplied ? image : image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    Plane p(i.width(), i.height());
    float *to = p.values.data();
    for (int y = 0; y < p.height; ++y) { const auto *l = reinterpret_cast<const QRgb *>(i.constScanLine(y)); for (int x = 0; x < p.width; ++x) *to++ = float(qAlpha(l[x])); }
    return p;
}
Plane Plane::reduced(int by, int more) const
{
    Plane o((width + by - 1) / by + more * 2, (height + by - 1) / by + more * 2);
    const float part = 1.0f / float(by * by);
    for (int y = 0; y < height; ++y) {
        const float *from = values.constData() + qsizetype(y) * width;
        float *to = o.values.data() + qsizetype(y / by + more) * o.width + more;
        for (int x = 0; x < width; ++x) to[x / by] += from[x] * part;
    }
    return o;
}
QImage Plane::tinted(const QColor &c) const
{
    std::array<QRgb, 256> colours;
    for (int a = 0; a < 256; ++a) { QColor k = c; k.setAlphaF(float(c.alphaF() * a / 255)); colours[size_t(a)] = qPremultiply(k.rgba()); }
    QImage o(width, height, QImage::Format_ARGB32_Premultiplied);
    const float *from = values.constData();
    for (int y = 0; y < height; ++y) { auto *l = reinterpret_cast<QRgb *>(o.scanLine(y)); for (int x = 0; x < width; ++x) l[x] = colours[size_t(qBound(0, int(*from++ + 0.5f), 255))]; }
    return o;
}

namespace {
/// Three boxes with soft ends come close to a bell curve, at the same price for every size.
struct Box { int radius = 0; float full = 1, edge = 0; };
Box boxFor(double sigma)
{
    const double part = sigma * sigma / 3;
    const int r = int(std::floor(0.5 * std::sqrt(12 * part + 1) - 0.5));
    const double edge = qMax(0.0, (2 * r + 1) * (r * (r + 1) - 3 * part) / (6 * (part - (r + 1.0) * (r + 1.0)))), sum = 2 * r + 1 + 2 * edge;
    return {r, float(1 / sum), float(edge / sum)};
}
void row(const float *in, float *out, int n, const Box &b)
{
    const int r = b.radius;
    const auto at = [&](int i) { return i >= 0 && i < n ? in[i] : 0.0f; };
    double sum = 0;
    for (int i = -r; i <= r; ++i) sum += double(at(i));
    for (int x = 0; x < n; ++x) {
        out[x] = float(sum) * b.full + (at(x - r - 1) + at(x + r + 1)) * b.edge;
        sum += double(at(x + r + 1)) - double(at(x - r));
    }
}
/// Rows, written as columns; done twice everything is in place again.
template<class Row> void turned(Plane &p, Row work)
{
    for (int pass = 0; pass < 2; ++pass) {
        Plane o(p.height, p.width);
        QList<float> a(p.width), b(p.width);
        for (int y = 0; y < p.height; ++y) {
            std::copy_n(p.values.constData() + qsizetype(y) * p.width, p.width, a.data());
            work(a, b);
            float *to = o.values.data() + y;
            for (int x = 0; x < p.width; ++x, to += o.width) *to = a[x];
        }
        p = std::move(o);
    }
}
}
void gauss(Plane &p, double sigma)
{
    if (sigma < 0.05 || p.width <= 0 || p.height <= 0) return;
    const Box b = boxFor(sigma);
    turned(p, [&](QList<float> &a, QList<float> &x) { for (int i = 0; i < 3; ++i) { row(a.constData(), x.data(), int(a.size()), b); a.swap(x); } });
}
void tent(Plane &p, int size, bool extendsEdge)
{
    if (size < 2 || p.width <= 0 || p.height <= 0) return;
    turned(p, [&](QList<float> &a, QList<float> &x) {
        const int n = int(a.size());
        // The first box reaches back, the second ahead: together they are even.
        for (int pass = 0; pass < 2; ++pass) {
            const int from = pass ? 0 : 1 - size;
            const auto at = [&](int i) { return i >= 0 && i < n ? a[i] : extendsEdge ? a[qBound(0, i, n - 1)] : 0.0f; };
            double sum = 0;
            for (int i = 0; i < size; ++i) sum += double(at(from + i));
            for (int i = 0; i < n; ++i) { x[i] = float(sum / size); sum += double(at(i + from + size)) - double(at(i + from)); }
            a.swap(x);
        }
    });
}
QImage smooth(const QImage &image, const QSize &size)
{
    const QImage s = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QImage o(size, QImage::Format_ARGB32_Premultiplied);
    if (s.isNull() || size.isEmpty()) return {};
    // Four pixels in each direction, weighed so that neither the picture nor its slope jumps.
    struct Four { int at[4]; float part[4]; };
    const auto list = [](int from, int to) {
        QList<Four> l(to);
        for (int i = 0; i < to; ++i) {
            const double x = (i + 0.5) * from / to - 0.5, f = std::floor(x), t = x - f, u = 1 - t;
            const double w[4] = {u * u * u / 6, (3 * t * t * t - 6 * t * t + 4) / 6, (3 * u * u * u - 6 * u * u + 4) / 6, t * t * t / 6};
            for (int k = 0; k < 4; ++k) { l[i].at[k] = qBound(0, int(f) - 1 + k, from - 1); l[i].part[k] = float(w[k]); }
        }
        return l;
    };
    const auto across = list(s.width(), size.width()), down = list(s.height(), size.height());
    QList<std::array<float, 4>> rows(qsizetype(size.width()) * s.height());
    for (int y = 0; y < s.height(); ++y) {
        const auto *l = reinterpret_cast<const QRgb *>(s.constScanLine(y));
        for (int x = 0; x < size.width(); ++x) {
            std::array<float, 4> c{};
            for (int k = 0; k < 4; ++k) { const QRgb v = l[across[x].at[k]]; const float p = across[x].part[k]; c[0] += float(qRed(v)) * p; c[1] += float(qGreen(v)) * p; c[2] += float(qBlue(v)) * p; c[3] += float(qAlpha(v)) * p; }
            rows[qsizetype(y) * size.width() + x] = c;
        }
    }
    for (int y = 0; y < size.height(); ++y) {
        auto *l = reinterpret_cast<QRgb *>(o.scanLine(y));
        for (int x = 0; x < size.width(); ++x) {
            float c[4] = {};
            for (int k = 0; k < 4; ++k) { const auto &v = rows[qsizetype(down[y].at[k]) * size.width() + x]; for (int n = 0; n < 4; ++n) c[n] += v[size_t(n)] * down[y].part[k]; }
            const int a = qBound(0, qRound(c[3]), 255);
            l[x] = qRgba(qBound(0, qRound(c[0]), a), qBound(0, qRound(c[1]), a), qBound(0, qRound(c[2]), a), a);
        }
    }
    return o;
}

} // namespace amvon::blur
