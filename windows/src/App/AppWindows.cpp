#include "AppWindows.h"
#include "System.h"
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQuickItem>
#include <QResizeEvent>
#include <QScreen>
#include <algorithm>

namespace amvon {

/// A remembered place may be on a monitor that is gone, or larger than the one that is there now.
static void bringOntoScreen(QQuickWindow *w)
{
    const QRect r = w->geometry();
    QScreen *best = nullptr;
    int most = 0;
    for (auto *s : QGuiApplication::screens()) { const QRect i = s->availableGeometry().intersected(r); const int n = i.width() * i.height(); if (n > most) { most = n; best = s; } }
    // The bar has to be within reach, not just a corner of the window.
    const bool reachable = best && best->availableGeometry().intersects(QRect(r.x() + 80, r.y(), qMax(1, r.width() - 160), 48));
    if (!best) best = QGuiApplication::primaryScreen();
    if (!best) return;
    w->setScreen(best);
    const QRect a = best->availableGeometry();
    const QSize size = r.size().boundedTo(a.size()).expandedTo(w->minimumSize().boundedTo(a.size()));
    if (w->minimumWidth() > a.width()) w->setMinimumWidth(a.width());
    if (w->minimumHeight() > a.height()) w->setMinimumHeight(a.height());
    if (reachable && size == r.size()) return;
    QRect to(QPoint(), size);
    if (reachable) to.moveTo(qBound(a.left(), r.x(), a.right() - size.width() + 1), qBound(a.top(), r.y(), a.bottom() - size.height() + 1));
    else to.moveCenter(a.center());
    w->setGeometry(to);
}

/// Another window is open just where this one was left: both would look like one.
static bool isTaken(const QQuickWindow *w)
{
    const auto open = QGuiApplication::topLevelWindows();
    return std::any_of(open.cbegin(), open.cend(), [w](const QWindow *o) { return o != w && o->isVisible() && o->type() == Qt::Window && o->position() == w->position(); });
}

void Windows::settle(QQuickWindow *w)
{
    QResizeEvent e(w->size(), {});
    QCoreApplication::sendEvent(w, &e);
}

Windows::Windows(AppContext *c, QQmlApplicationEngine *e, bool visible, QObject *parent) : QObject(parent), context(c), engine(e), visible(visible)
{
    connect(c->ui(), &UIRegistry::windowRequested, this, [this](const QString &id) { open(id); });
    c->ui()->newWindow = [this](const QString &title, const QUrl &view, const QVariantMap &properties) { return open(title, view, properties); };
}
QQuickWindow *Windows::open(const QString &id)
{
    if (auto w = all.value(id)) {
        if (visible) { if (w->windowStates() & Qt::WindowMinimized) w->showNormal(); else w->show(); w->raise(); w->requestActivate(); }
        return w;
    }
    QString file = QStringLiteral("ModuleWindow");
    QVariantMap properties;
    if (id == u"tray") { auto *w = make(QStringLiteral("TrayWindow")); if (w) { settle(w); all.insert(id, w); } return w; } // only for pictures: see Tray
    if (id == u"main") file = QStringLiteral("MainWindow");
    else if (id == u"settings") file = QStringLiteral("SettingsWindow");
    else {
        QVariantMap found;
        for (const auto &e : context->ui()->entries(QStringLiteral("window"))) if (e.toMap().value("id") == id) found = e.toMap();
        if (found.isEmpty()) { qWarning("Amvon: there is no window named %s", qPrintable(id)); return nullptr; }
        properties = {{"title", found["title"]}, {"view", found["view"]}, {"name", id}};
    }
    auto *w = present(make(file, properties));
    if (w) all.insert(id, w);
    return w;
}
QQuickWindow *Windows::open(const QString &title, const QUrl &view, const QVariantMap &properties)
{
    auto *w = present(make(QStringLiteral("ModuleWindow"), {{"title", title}, {"view", view}, {"name", QStringLiteral("own")}, {"properties", properties}}));
    if (w) connect(w, &QWindow::visibleChanged, w, [w](bool on) { if (!on) w->deleteLater(); });
    return w;
}
QQuickWindow *Windows::make(const QString &file, const QVariantMap &properties)
{
    QQmlComponent component(engine, QUrl(QStringLiteral("qrc:/qt/qml/Amvon/App/") + file + QStringLiteral(".qml")));
    auto *w = qobject_cast<QQuickWindow *>(component.createWithInitialProperties(properties));
    if (!w) { for (const auto &e : component.errors()) qWarning().noquote() << e.toString(); return nullptr; }
    static_cast<QObject *>(w)->setParent(this);
    return w;
}
QQuickWindow *Windows::present(QQuickWindow *w)
{
    if (!w) return nullptr;
    connect(w, SIGNAL(systemMenuWanted()), this, SLOT(systemMenu()));
    if (visible) {
        while (isTaken(w)) w->setPosition(w->position() + QPoint(24, 24));
        bringOntoScreen(w); // before the window is made: it gets the scaling of its screen right away
        platform::frame(w);
        platform::dress(w);
        if (w->property("startsMaximized").toBool()) w->showMaximized(); else w->show();
        w->requestActivate();
    }
    else settle(w);
    return w;
}

void Windows::systemMenu()
{
    if (auto *w = qobject_cast<QQuickWindow *>(sender())) platform::systemMenu(w);
}

} // namespace amvon
