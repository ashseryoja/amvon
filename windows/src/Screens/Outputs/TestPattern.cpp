#include "TestPattern.h"
#include <QFont>
#include <QPainter>
#include <cmath>

namespace amvon {

QString title(TestPattern p)
{
    switch (p) {
    case TestPattern::Grid: return QStringLiteral("Grid and circles");
    case TestPattern::Bars: return QStringLiteral("Colour bars");
    case TestPattern::Ramp: return QStringLiteral("Grey steps");
    case TestPattern::White: return QStringLiteral("White");
    case TestPattern::Black: return QStringLiteral("Black");
    case TestPattern::Red: return QStringLiteral("Red");
    case TestPattern::Green: return QStringLiteral("Green");
    case TestPattern::Blue: break;
    }
    return QStringLiteral("Blue");
}

static void drawGrid(QPainter &p, const QRectF &all, const ProSize &size, const QString &name)
{
    const QColor ground = QColor::fromRgbF(0.05f, 0.05f, 0.06f);
    p.fillRect(all, ground);
    const double w = all.width(), h = all.height(), step = h / 12, line = qMax(1.0, h / 540), midX = w / 2, midY = h / 2;
    p.setPen(QPen(QColor(255, 255, 255, 89), line));
    for (double x = std::fmod(midX, step); x <= w; x += step) p.drawLine(QPointF(x, 0), QPointF(x, h));
    for (int i = 0; i <= 12; ++i) p.drawLine(QPointF(0, i * step), QPointF(w, i * step));
    p.setPen(QPen(Qt::white, line * 2));
    p.setBrush(Qt::NoBrush);
    p.drawRect(all.adjusted(line, line, -line, -line));
    p.setRenderHint(QPainter::Antialiasing);
    p.drawEllipse(QPointF(midX, midY), h * 0.42, h * 0.42);
    for (const double x : {0.0, 1.0}) for (const double y : {0.0, 1.0}) p.drawEllipse(QPointF(x * (w - 3 * step) + 1.5 * step, y * (h - 3 * step) + 1.5 * step), step, step);
    p.drawLine(QPointF(midX, 0), QPointF(midX, h));
    p.drawLine(QPointF(0, midY), QPointF(w, midY));
    QFont f;
    f.setPixelSize(qMax(1, int(h * 0.06)));
    f.setWeight(QFont::DemiBold);
    p.setFont(f);
    const QString words = QStringLiteral("%1\n%2 × %3").arg(name).arg(int(size.width)).arg(int(size.height));
    const QRectF r = p.boundingRect(all, Qt::AlignCenter, words);
    p.fillRect(r.adjusted(-h * 0.03, -h * 0.02, h * 0.03, h * 0.02), ground);
    p.drawText(r, Qt::AlignCenter, words);
}

QImage picture(TestPattern pattern, const ProSize &size, const QString &name)
{
    const double k = qMin(1.0, 3840 / qMax(1.0, qMax(size.width, size.height)));
    const int w = qMax(16, int(std::lround(size.width * k))), h = qMax(16, int(std::lround(size.height * k)));
    QImage i(w, h, QImage::Format_ARGB32_Premultiplied);
    const auto grey = [](double v) { const int n = int(std::lround(v * 255)); return QColor(n, n, n); };
    switch (pattern) {
    case TestPattern::White: i.fill(Qt::white); return i;
    case TestPattern::Black: i.fill(Qt::black); return i;
    case TestPattern::Red: i.fill(QColor(255, 0, 0)); return i;
    case TestPattern::Green: i.fill(QColor(0, 255, 0)); return i;
    case TestPattern::Blue: i.fill(QColor(0, 0, 255)); return i;
    default: break;
    }
    i.fill(Qt::black);
    QPainter p(&i);
    if (pattern == TestPattern::Ramp) {
        for (int n = 0; n < 16; ++n) p.fillRect(QRectF(w * n / 16.0, 0, w / 16.0 + 1, h / 2.0), grey(n / 15.0));
        for (int x = 0; x < w; ++x) p.fillRect(QRectF(x, h / 2.0, 1, h / 2.0), grey(double(x) / w));
    } else if (pattern == TestPattern::Bars) {
        const int c = 191;
        const QColor row[] = {{c, c, c}, {c, c, 0}, {0, c, c}, {0, c, 0}, {c, 0, c}, {c, 0, 0}, {0, 0, c}};
        const double foot[] = {0, 0.03, 0.06, 0.1, 0.9, 0.95, 1};
        for (int n = 0; n < 7; ++n) {
            p.fillRect(QRectF(w * n / 7.0, 0, w / 7.0 + 1, h * 0.7), row[n]);
            p.fillRect(QRectF(w * n / 7.0, h * 0.7, w / 7.0 + 1, h * 0.3 + 1), grey(foot[n]));
        }
    } else drawGrid(p, QRectF(0, 0, w, h), size, name);
    return i;
}

} // namespace amvon
