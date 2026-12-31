#include "Pickers.h"
#include <QCursor>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QQmlEngine>
#include <QScreen>
#include <algorithm>

namespace amvon {

QVariantList Colors::basic()
{
    static const QVariantList l = [] {
        QVariantList out;
        for (const auto &c : {QColor::fromRgbF(1, 1, 1), QColor::fromRgbF(0.75, 0.75, 0.75), QColor::fromRgbF(0.4, 0.4, 0.4), QColor::fromRgbF(0, 0, 0), QColor::fromRgbF(0.96, 0.80, 0.35), QColor::fromRgbF(0.93, 0.52, 0.24), QColor::fromRgbF(0.85, 0.26, 0.27), QColor::fromRgbF(0.82, 0.36, 0.60), QColor::fromRgbF(0.50, 0.38, 0.78), QColor::fromRgbF(0.24, 0.44, 0.80), QColor::fromRgbF(0.18, 0.62, 0.72), QColor::fromRgbF(0.30, 0.64, 0.40)}) out.append(QVariant::fromValue(c));
        return out;
    }();
    return l;
}
bool Colors::isOwn(const QColor &c)
{
    for (const auto &b : basic()) if (b.value<QColor>().rgb() == c.rgb()) return false;
    return true;
}

// MARK: Colours of the screen
void Eyedropper::pick(const QJSValue &f)
{
    finish({});
    then = f;
    const auto *front = QGuiApplication::focusWindow();
    const auto tops = QGuiApplication::topLevelWindows();
    for (auto *s : QGuiApplication::screens()) {
        const bool isOutput = !(front && front->screen() == s) && std::any_of(tops.cbegin(), tops.cend(), [&](const QWindow *w) { return w->isVisible() && w->geometry().contains(s->geometry()); });
        if (isOutput) continue;
        const QImage image = s->grabWindow().toImage();
        if (image.isNull()) continue;
        auto *w = new ScreenStill(s, image, this);
        windows.append(w);
        w->show();
        if (s->geometry().contains(QCursor::pos())) w->requestActivate();
    }
}
void Eyedropper::finish(const QColor &c)
{
    const auto all = std::exchange(windows, {});
    for (const auto &w : all) if (w) { w->hide(); w->deleteLater(); }
    const auto f = std::exchange(then, QJSValue());
    if (c.isValid() && f.isCallable()) if (auto *engine = qjsEngine(this)) f.call({engine->toScriptValue(c)});
}
ScreenStill::ScreenStill(QScreen *s, const QImage &image, Eyedropper *owner) : still(image), owner(owner)
{
    setFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool);
    setScreen(s);
    setGeometry(s->geometry());
    setCursor(Qt::CrossCursor);
    pointer = QCursor::pos() - s->geometry().topLeft();
    isInside = s->geometry().contains(QCursor::pos());
}
static QPoint pixel(const QImage &i, const QPointF &p, double density) { return {qBound(0, int(p.x() * density), i.width() - 1), qBound(0, int(p.y() * density), i.height() - 1)}; }
QColor ScreenStill::at(const QPointF &p) const { return still.pixelColor(pixel(still, p, width() > 0 ? still.width() / double(width()) : 1)); }
void ScreenStill::paintGlass(QPainter *p, const QImage &image, const QPointF &at, double density)
{
    // Eleven pixels each way, twelve points large; the one in the middle is taken.
    const int n = 11;
    const double z = 12, side = n * z;
    const QPoint mid = pixel(image, at, density);
    const QRectF r(at.x() - side / 2, at.y() - side / 2, side, side);
    QPainterPath round;
    round.addEllipse(r);
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->setClipPath(round);
    p->fillRect(r, Qt::black);
    p->setRenderHint(QPainter::Antialiasing, false);
    for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) {
        const QPoint q(mid.x() + x - n / 2, mid.y() + y - n / 2);
        if (image.rect().contains(q)) p->fillRect(QRectF(r.x() + x * z, r.y() + y * z, z, z), image.pixelColor(q));
    }
    p->setPen(QPen(Qt::black, 3)); p->drawRect(QRectF(at.x() - z / 2, at.y() - z / 2, z, z));
    p->setPen(QPen(Qt::white, 1)); p->drawRect(QRectF(at.x() - z / 2, at.y() - z / 2, z, z));
    p->restore();
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->setPen(QPen(QColor(0, 0, 0, 160), 4)); p->drawEllipse(r);
    p->setPen(QPen(Qt::white, 2)); p->drawEllipse(r);
    p->restore();
}
void ScreenStill::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.drawImage(QRectF(0, 0, width(), height()), still);
    if (isInside) paintGlass(&p, still, pointer, still.width() / double(qMax(1, width())));
}
void ScreenStill::mouseMoveEvent(QMouseEvent *e) { pointer = e->position(); isInside = true; update(); }
void ScreenStill::mousePressEvent(QMouseEvent *e) { owner->finish(e->button() == Qt::LeftButton ? at(e->position()) : QColor()); }
void ScreenStill::keyPressEvent(QKeyEvent *e) { if (e->key() == Qt::Key_Escape) owner->finish({}); }
bool ScreenStill::event(QEvent *e)
{
    if (e->type() == QEvent::Leave) { isInside = false; update(); }
    if (e->type() == QEvent::Enter) { isInside = true; requestActivate(); }
    return QRasterWindow::event(e);
}

} // namespace amvon
