#include "Tray.h"
#include <QCursor>
#include <QGuiApplication>
#include <QPainter>
#include <QScreen>
#include <QSettings>
#include <QtMath>

namespace amvon {

/// Over the icon if the taskbar lies below, under it if it lies above, and always within `room`.
static constexpr QRect beside(QRect icon, QSize size, QRect room)
{
    const int width = qMin(size.width(), room.width()), height = qMin(size.height(), room.height());
    const int x = qBound(room.left(), icon.x() + icon.width() / 2 - width / 2, room.right() + 1 - width);
    return QRect(x, icon.center().y() > room.center().y() ? room.bottom() + 1 - height : room.top(), width, height);
}
static_assert(beside(QRect(1700, 1040, 24, 40), QSize(344, 500), QRect(8, 8, 1904, 1024)) == QRect(1540, 532, 344, 500), "a taskbar at the bottom");
static_assert(beside(QRect(1890, 0, 24, 40), QSize(344, 500), QRect(8, 48, 1904, 1024)) == QRect(1568, 48, 344, 500), "at the top, in the corner");
static_assert(beside(QRect(0, 1000, 60, 24), QSize(344, 2000), QRect(68, 8, 1844, 1064)) == QRect(68, 8, 344, 1064), "at the left, and too much to show");

Tray::Tray(AppContext *c, Windows *w, QObject *parent) : QObject(parent), context(c), windows(w)
{
    auto *ui = c->ui();
#ifdef Q_OS_WIN
    ui->setHasTray(true);
#endif
    ui->setShowsTray(QSettings().value(QStringLiteral("Tray/shown"), true).toBool());
    connect(ui, &UIRegistry::showsTrayChanged, this, [this, ui] { QSettings().setValue(QStringLiteral("Tray/shown"), ui->showsTray()); update(); });
    connect(c->live(), &LiveState::activeLayersChanged, this, [this] { if (icon) icon->renew(); });
    update();
}
void Tray::update()
{
    if (!context->ui()->showsTray()) { icon.reset(); if (panel) panel->hide(); return; }
    if (icon || !(icon = platform::makeTrayIcon(QStringLiteral("Amvon")))) return;
    icon->picture = [this](int size) {
        QImage i = QImage(QStringLiteral(":/amvon/icon.png")).scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_ARGB32_Premultiplied);
        if (context->live()->activeLayers().isEmpty()) return i;
        // Red means the same here as everywhere: something is on the screens.
        QPainter p(&i);
        p.setRenderHint(QPainter::Antialiasing);
        const qreal d = size * 0.44;
        p.setCompositionMode(QPainter::CompositionMode_Clear); p.setBrush(Qt::black); p.setPen(Qt::NoPen); p.drawEllipse(QRectF(size - d - size * 0.06, size - d - size * 0.06, d + size * 0.12, d + size * 0.12));
        p.setCompositionMode(QPainter::CompositionMode_SourceOver); p.setBrush(QColor(237, 33, 33)); p.drawEllipse(QRectF(size - d, size - d, d, d));
        return i;
    };
    icon->clicked = [this] { toggle(); };
    icon->menu = {{QStringLiteral("Open Amvon"), [this] { windows->open(QStringLiteral("main")); }}, {QStringLiteral("Quit Amvon"), [this] { if (auto *w = windows->window(QStringLiteral("main"))) w->close(); }}};
    icon->renew();
}
void Tray::toggle()
{
    if (panel && panel->isVisible()) return panel->hide();
    // A click on the icon takes the window its focus, which closes it, before the click arrives here.
    if (closed.isValid() && closed.elapsed() < 300) return;
    if (!panel) {
        panel = windows->make(QStringLiteral("TrayWindow"));
        if (!panel) return;
        connect(panel, &QWindow::activeChanged, this, [this] { if (panel && !panel->isActive()) panel->hide(); });
        connect(panel, &QWindow::visibleChanged, this, [this](bool on) { if (!on) closed.start(); });
        connect(panel, SIGNAL(tallChanged()), this, SLOT(place()), Qt::QueuedConnection);
    }
    place();
    panel->show(); panel->raise(); panel->requestActivate();
}
void Tray::place()
{
    if (!panel) return;
    QRect at = icon ? icon->place() : QRect();
    if (at.isEmpty()) at = QRect(QCursor::pos(), QSize(1, 1));
    const auto *s = QGuiApplication::screenAt(at.center());
    if (!s) s = QGuiApplication::primaryScreen();
    if (s) panel->setGeometry(beside(at, QSize(panel->width(), qCeil(panel->property("tall").toReal())), s->availableGeometry().adjusted(8, 8, -8, -8)));
}

} // namespace amvon
