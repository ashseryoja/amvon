#include "Desktop.h"
#include "Feature.h"
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QUrl>
#include <QWindow>

using namespace Qt::StringLiterals;

namespace amvon::desktop {

std::function<QStringList(const Choice &)> answer;

static int count = 0;
static bool isQuiet() { static const bool quiet = qEnvironmentVariableIsSet("AMVON_SILENT"); return quiet; }
void beep() { ++count; if (!isQuiet()) system::beep(); }
int beeps() { return count; }
void reveal(const QStringList &paths) { QStringList l = paths; l.removeAll(QString()); if (!l.isEmpty() && !isQuiet()) system::reveal(l); }
QString revealTitle()
{
#ifdef Q_OS_MACOS
    return u"Show in Finder"_s;
#else
    return u"Show in File Explorer"_s;
#endif
}

/// A dialog made for once, over the window in front.
static void show(const QByteArray &type, const QVariantMap &properties, const std::function<void(QObject *)> &take)
{
    auto *app = AppContext::instance();
    auto *engine = app ? qobject_cast<QQmlEngine *>(app->property("engine").value<QObject *>()) : nullptr;
    if (!engine) return;
    QQmlComponent c(engine);
    c.setData("import QtQuick.Dialogs\n" + type + " {}", QUrl());
    QObject *dialog = c.create();
    if (!dialog) { app->ui()->notices()->post(c.errorString()); return; }
    dialog->setParent(app);
    for (auto i = properties.begin(); i != properties.end(); ++i) dialog->setProperty(i.key().toLatin1().constData(), i.value());
    if (auto *w = QGuiApplication::focusWindow()) dialog->setProperty("parentWindow", QVariant::fromValue<QWindow *>(w));
    // Its signals are known by name only: the type lives in QML.
    class Ear : public QObject {
    public:
        std::function<void(bool)> done;
        using QObject::QObject;
        int qt_metacall(QMetaObject::Call call, int id, void **a) override { id = QObject::qt_metacall(call, id, a); if (id < 0 || call != QMetaObject::InvokeMetaMethod) return id; if (id < 2) done(id == 0); return id - 2; }
    };
    auto *ear = new Ear(dialog);
    ear->done = [dialog, take](bool yes) { if (yes) take(dialog); dialog->deleteLater(); };
    const int base = QObject::staticMetaObject.methodCount();
    QMetaObject::connect(dialog, dialog->metaObject()->indexOfSignal("accepted()"), ear, base);
    QMetaObject::connect(dialog, dialog->metaObject()->indexOfSignal("rejected()"), ear, base + 1);
    QMetaObject::invokeMethod(dialog, "open");
}
void choose(const Choice &c, std::function<void(const QStringList &)> then)
{
    if (answer) { if (const auto l = answer(c); !l.isEmpty()) then(l); return; }
    QVariantMap p{{u"title"_s, c.title}};
    if (!c.button.isEmpty()) p.insert(u"acceptLabel"_s, c.button);
    if (!c.start.isEmpty() && QFileInfo::exists(c.start)) p.insert(u"currentFolder"_s, QUrl::fromLocalFile(c.start));
    if (c.folder) {
        show("FolderDialog", p, [then](QObject *d) { if (const QString f = d->property("selectedFolder").toUrl().toLocalFile(); !f.isEmpty()) then({files::standard(f)}); });
        return;
    }
    p.insert(u"fileMode"_s, c.many ? 1 : 0); // OpenFiles, OpenFile
    if (!c.endings.isEmpty()) p.insert(u"nameFilters"_s, QStringList{c.kinds + u" (*."_s + c.endings.join(u" *."_s) + u')', u"All files (*)"_s});
    show("FileDialog", p, [then](QObject *d) {
        QStringList l;
        for (const auto &u : d->property("selectedFiles").value<QList<QUrl>>()) if (u.isLocalFile()) l.append(files::standard(u.toLocalFile()));
        if (!l.isEmpty()) then(l);
    });
}
void save(const QString &title, const QString &name, const QString &ending, std::function<void(const QString &)> then)
{
    if (answer) { Choice c; c.title = title; c.start = files::safeName(name) + u'.' + ending; if (const auto l = answer(c); !l.isEmpty()) then(l[0]); return; }
    const QVariantMap p{{u"title"_s, title}, {u"fileMode"_s, 2}, {u"defaultSuffix"_s, ending}, {u"nameFilters"_s, QStringList{ending.toUpper() + u" (*."_s + ending + u')'}},
                        {u"selectedFile"_s, QUrl::fromLocalFile(QDir::homePath() + u"/Documents/"_s + files::safeName(name) + u'.' + ending)}};
    show("FileDialog", p, [then, ending](QObject *d) { if (QString f = d->property("selectedFile").toUrl().toLocalFile(); !f.isEmpty()) { if (QFileInfo(f).suffix().compare(ending, Qt::CaseInsensitive)) f += u'.' + ending; then(files::standard(f)); } });
}

} // namespace amvon::desktop
