#include "DragPicture.h"
#include "Render/SlideRenderer.h"
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QQuickWindow>

namespace amvon::dragpicture {

static QPixmap canvas(const QSizeF &size, qreal ratio) { QPixmap p((size * ratio).toSize()); p.setDevicePixelRatio(ratio); p.fill(Qt::transparent); return p; }
static qreal ratioOf(QQuickItem *i) { return i && i->window() ? i->window()->effectiveDevicePixelRatio() : 1; }

QPixmap label(const QString &words, QQuickItem *from)
{
    QFont font(QGuiApplication::font());
    font.setPixelSize(13);
    const QFontMetricsF m(font);
    const QString t = m.elidedText(words, Qt::ElideMiddle, 260);
    auto p = canvas({m.horizontalAdvance(t) + 24, 28}, ratioOf(from));
    QPainter g(&p);
    g.setRenderHint(QPainter::Antialiasing);
    g.setPen(QPen(QColor(255, 255, 255, 40), 1));
    g.setBrush(QColor(30, 30, 30, 235));
    const QRectF r(QPointF(0.5, 0.5), p.deviceIndependentSize() - QSizeF(1, 1));
    g.drawRoundedRect(r, 8, 8);
    g.setFont(font);
    g.setPen(Qt::white);
    g.drawText(r, Qt::AlignCenter, t);
    g.end();
    return p;
}
QPixmap slide(const std::optional<ProSlide> &slide, int several, QQuickItem *from)
{
    const qreal ratio = ratioOf(from);
    const double aspect = slide ? slide->size().width / qMax(1.0, slide->size().height) : 16.0 / 9;
    auto p = canvas({150 + 8.0, 150 / aspect + 8.0}, ratio);
    QPainter g(&p);
    g.setRenderHint(QPainter::Antialiasing);
    const QRectF r(0, 0, 150, 150 / aspect);
    if (several > 1) { g.setPen(QPen(QColor(255, 255, 255, 60), 1)); g.setBrush(QColor(24, 24, 24)); g.drawRoundedRect(r.translated(7, 7), 8, 8); }
    QPainterPath shape;
    shape.addRoundedRect(r, 8, 8);
    g.fillPath(shape, Qt::black);
    g.save();
    g.setClipPath(shape);
    if (slide) g.drawImage(r, SlideRenderer().draw(*slide, (r.size() * ratio).toSize()));
    g.restore();
    g.setPen(QPen(QColor(255, 255, 255, 90), 1));
    g.setBrush(Qt::NoBrush);
    g.drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);
    if (several > 1) {
        QFont font(QGuiApplication::font());
        font.setPixelSize(12);
        const QRectF b(r.right() - 30, r.top() + 6, 24, 18);
        g.setPen(Qt::NoPen); g.setBrush(Qt::white); g.drawRoundedRect(b, 9, 9);
        g.setPen(Qt::black); g.setFont(font); g.drawText(b, Qt::AlignCenter, QString::number(several));
    }
    g.end();
    return p;
}

} // namespace amvon::dragpicture
