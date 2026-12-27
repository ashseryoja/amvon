#include "Pick.h"
#include "Core/Feature.h"
#include <QFileInfo>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickWindow>

namespace amvon::pick {

std::function<QStringList(const Choice &)> answer;

void reveal(const QString &path) { if (!path.isEmpty() && !qEnvironmentVariableIsSet("AMVON_SILENT")) system::reveal(path); }
QString revealTitle()
{
#ifdef Q_OS_MACOS
    return QStringLiteral("Show in Finder");
#else
    return QStringLiteral("Show in File Explorer");
#endif
}
void open(const Choice &c, std::function<void(const QStringList &)> then)
{
    if (answer) { if (const auto l = answer(c); !l.isEmpty()) then(l); return; }
    auto *app = AppContext::instance();
    auto *engine = app ? qobject_cast<QQmlEngine *>(app->property("engine").value<QObject *>()) : nullptr;
    if (!engine) return;
    auto *r = new Request(app);
    r->title = c.title; r->button = c.button; r->many = c.many;
    if (!c.patterns.isEmpty()) r->filters = QStringList{c.kinds + QStringLiteral(" (") + c.patterns + u')', QStringLiteral("All files (*)")};
    if (!c.start.isEmpty() && QFileInfo::exists(c.start)) r->start = QUrl::fromLocalFile(c.start);
    QQmlComponent m(engine, QUrl(c.folder ? QStringLiteral("qrc:/qt/qml/Amvon/MediaAudio/PickFolder.qml") : QStringLiteral("qrc:/qt/qml/Amvon/MediaAudio/PickFiles.qml")));
    QObject *dialog = m.createWithInitialProperties({{QStringLiteral("request"), QVariant::fromValue<QObject *>(r)}});
    if (!dialog) { emit app->ui()->notice(m.errorString(), true); r->deleteLater(); return; }
    dialog->setParent(r);
    r->done = [r, then](const QList<QUrl> &urls) {
        QStringList l;
        for (const auto &u : urls) if (u.isLocalFile()) l.append(files::standard(u.toLocalFile()));
        r->deleteLater();
        if (!l.isEmpty()) then(l);
    };
    if (auto *w = QGuiApplication::focusWindow()) dialog->setProperty("parentWindow", QVariant::fromValue<QWindow *>(w));
    QMetaObject::invokeMethod(dialog, "open");
}

} // namespace amvon::pick
