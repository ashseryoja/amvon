#include "Shell.h"
#include "Core/Feature.h"
#include "Core/Workspace.h"
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImageReader>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QUrl>

using namespace Qt::StringLiterals;

namespace amvon::shell {

std::function<QStringList(const Choice &)> answer;

static bool isQuiet() { static const bool quiet = qEnvironmentVariableIsSet("AMVON_SILENT"); return quiet; }
void beep() { if (!isQuiet()) system::beep(); }
void reveal(const QString &path) { if (!path.isEmpty() && !isQuiet()) system::reveal(path); }

QImage picture(const QString &path, const QSize &size)
{
    QImageReader r(path);
    if (const QSize s = r.size(); r.canRead() && s.isValid()) {
        r.setAutoTransform(true);
        // JPEG is read smaller at once, which is many times faster.
        if (const QSize small = s.scaled(size, Qt::KeepAspectRatioByExpanding); small.width() < s.width()) r.setScaledSize(small);
        if (const QImage i = r.read(); !i.isNull()) return i;
    }
    return system::picture(path, size);
}

/// A dialog made for once, over the window in front.
static void show(const QByteArray &type, const QVariantMap &properties, const std::function<void(QObject *)> &take)
{
    auto *engine = qobject_cast<QQmlEngine *>(AppContext::instance()->property("engine").value<QObject *>());
    if (!engine) return;
    QQmlComponent c(engine);
    c.setData("import QtQuick.Dialogs\n" + type + " {}", QUrl());
    QObject *dialog = c.create();
    if (!dialog) { emit AppContext::instance()->ui()->notice(c.errorString(), true); return; }
    dialog->setParent(AppContext::instance());
    for (auto i = properties.begin(); i != properties.end(); ++i) dialog->setProperty(i.key().toLatin1().constData(), i.value());
    if (auto *w = qobject_cast<QQuickWindow *>(QGuiApplication::focusWindow())) dialog->setProperty("parentWindow", QVariant::fromValue<QWindow *>(w));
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
    if (!c.extensions.isEmpty()) p.insert(u"nameFilters"_s, QStringList{c.kinds + u" (*."_s + c.extensions.join(u" *."_s) + u')', u"All files (*)"_s});
    show("FileDialog", p, [then](QObject *d) {
        QStringList l;
        for (const auto &u : d->property("selectedFiles").value<QList<QUrl>>()) if (u.isLocalFile()) l.append(files::standard(u.toLocalFile()));
        if (!l.isEmpty()) then(l);
    });
}
void save(const QString &title, const QString &name, const QString &extension, std::function<void(const QString &)> then)
{
    if (answer) { Choice c; c.title = title; c.start = files::safeName(name) + u'.' + extension; if (const auto l = answer(c); !l.isEmpty()) then(l[0]); return; }
    const QVariantMap p{{u"title"_s, title}, {u"fileMode"_s, 2}, {u"defaultSuffix"_s, extension}, {u"nameFilters"_s, QStringList{extension.toUpper() + u" (*."_s + extension + u')'}},
                        {u"selectedFile"_s, QUrl::fromLocalFile(QDir::homePath() + u"/Documents/"_s + files::safeName(name) + u'.' + extension)}};
    show("FileDialog", p, [then, extension](QObject *d) { if (QString f = d->property("selectedFile").toUrl().toLocalFile(); !f.isEmpty()) { if (QFileInfo(f).suffix().compare(extension, Qt::CaseInsensitive)) f += u'.' + extension; then(files::standard(f)); } });
}

} // namespace amvon::shell
