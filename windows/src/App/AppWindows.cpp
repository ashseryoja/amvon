#include "AppWindows.h"
#include <QQmlComponent>

namespace amvon {

Windows::Windows(AppContext *c, QQmlApplicationEngine *e, bool visible, QObject *parent) : QObject(parent), context(c), engine(e), visible(visible)
{
    connect(c->ui(), &UIRegistry::windowRequested, this, [this](const QString &id) { open(id); });
}
QQuickWindow *Windows::open(const QString &id)
{
    if (auto w = all.value(id)) {
        if (visible) { if (w->windowStates() & Qt::WindowMinimized) w->showNormal(); else w->show(); w->raise(); w->requestActivate(); }
        return w;
    }
    QString file = QStringLiteral("ModuleWindow");
    QVariantMap properties;
    if (id == u"main") file = QStringLiteral("MainWindow");
    else if (id == u"settings") file = QStringLiteral("SettingsWindow");
    else {
        QVariantMap found;
        for (const auto &e : context->ui()->entries(QStringLiteral("window"))) if (e.toMap().value("id") == id) found = e.toMap();
        if (found.isEmpty()) { qWarning("Amvon: there is no window named %s", qPrintable(id)); return nullptr; }
        properties = {{"title", found["title"]}, {"view", found["view"]}, {"name", id}};
    }
    QQmlComponent component(engine, QUrl(QStringLiteral("qrc:/qt/qml/Amvon/App/") + file + QStringLiteral(".qml")));
    auto *w = qobject_cast<QQuickWindow *>(component.createWithInitialProperties(properties));
    if (!w) { for (const auto &e : component.errors()) qWarning().noquote() << e.toString(); return nullptr; }
    static_cast<QObject *>(w)->setParent(this);
    all.insert(id, w);
    if (visible) { w->show(); w->requestActivate(); }
    return w;
}

} // namespace amvon
