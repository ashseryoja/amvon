#pragma once
#include "Core/Feature.h"
#include <QPointer>
#include <QQmlApplicationEngine>
#include <QQuickWindow>

namespace amvon {

/// Opens the app's windows: the main one, settings, and those that modules register.
class Windows : public QObject {
    Q_OBJECT
public:
    Windows(AppContext *c, QQmlApplicationEngine *e, bool visible, QObject *parent = nullptr);
    QQuickWindow *open(const QString &id);
    /// For windows that are never shown, in snapshots: tells the contents the size.
    static void settle(QQuickWindow *w);
    QQuickWindow *window(const QString &id) const { return all.value(id); }
    /// A window for a view of a module that can be open several times. Deleted when it closes.
    QQuickWindow *open(const QString &title, const QUrl &view, const QVariantMap &properties);
    /// Makes one of the app's own windows without showing it.
    QQuickWindow *make(const QString &file, const QVariantMap &properties = {});
private slots:
    void systemMenu();
private:
    QQuickWindow *present(QQuickWindow *w);
    AppContext *context;
    QQmlApplicationEngine *engine;
    bool visible;
    QHash<QString, QPointer<QQuickWindow>> all;
};

} // namespace amvon
