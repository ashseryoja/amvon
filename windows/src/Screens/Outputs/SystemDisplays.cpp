#include "SystemDisplays.h"
#include "Core/System.h"
#include <QGuiApplication>
#include <QScreen>
#include <QWindow>

namespace amvon {

SystemDisplays::SystemDisplays(QObject *parent) : Displays(parent)
{
    // Plugging in one cable sends several notes in a row.
    settle.setSingleShot(true); settle.setInterval(400);
    connect(&settle, &QTimer::timeout, this, &Displays::changed);
    const auto later = [this] { settle.start(); };
    for (auto *s : QGuiApplication::screens()) watch(s);
    connect(qApp, &QGuiApplication::screenAdded, this, [this](QScreen *s) { watch(s); settle.start(); });
    // Windows moves what was on a display that is gone to one that is left, where the operator works. So this is told at once.
    connect(qApp, &QGuiApplication::screenRemoved, this, [this] { emit changed(); settle.start(); });
    connect(qApp, &QGuiApplication::primaryScreenChanged, this, later);
    connect(SystemEvents::shared(), &SystemEvents::woke, this, later);
}
void SystemDisplays::watch(QScreen *s)
{
    const auto later = [this] { settle.start(); };
    connect(s, &QScreen::geometryChanged, this, later);
    connect(s, &QScreen::logicalDotsPerInchChanged, this, later);
    connect(s, &QScreen::refreshRateChanged, this, later);
}
QList<DisplayInfo> SystemDisplays::displays() const { QList<DisplayInfo> l; for (const auto &m : native::monitors()) l.append(m.info); return l; }

namespace native {
std::optional<Monitor> monitor(quint32 display) { for (const auto &m : monitors()) if (m.info.id == display) return m; return std::nullopt; }

#ifndef Q_OS_WIN
QList<Monitor> monitors()
{
    QList<Monitor> l;
    for (auto *s : QGuiApplication::screens()) {
        const QRect g = s->geometry();
        const double k = s->devicePixelRatio();
        const QString name = s->name().isEmpty() ? QStringLiteral("Display") : s->name(), own = name + s->serialNumber();
        l.append({s, {quint32(qHash(own)), own, name, g, QSizeF(g.size()) * k, s->refreshRate(), s == QGuiApplication::primaryScreen()}, QRect(QPoint(qRound(g.x() * k), qRound(g.y() * k)), g.size() * k)});
    }
    return l;
}
void keepAwake(bool) {}
void dress(QWindow *, bool) {}
void place(QWindow *w, const QRect &pixels)
{
    const double k = w->devicePixelRatio();
    w->setGeometry(QRect(QPoint(qRound(pixels.x() / k), qRound(pixels.y() / k)), QSize(qRound(pixels.width() / k), qRound(pixels.height() / k))));
}
void reveal(QWindow *) {}
bool message(QWindow *, void *, qintptr *, const std::optional<QRect> &, double) { return false; }
void takeKeys(QWindow *w) { w->raise(); w->requestActivate(); }
#endif
}

} // namespace amvon
