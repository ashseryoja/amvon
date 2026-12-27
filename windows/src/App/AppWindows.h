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
    QQuickWindow *window(const QString &id) const { return all.value(id); }
private slots:
    void systemMenu();
private:
    AppContext *context;
    QQmlApplicationEngine *engine;
    bool visible;
    QHash<QString, QPointer<QQuickWindow>> all;
};

} // namespace amvon
