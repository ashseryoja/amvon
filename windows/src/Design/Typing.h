#pragma once
#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>
#include <qqmlregistration.h>

namespace amvon {

/// Says when the pointer goes down in the window anywhere but on `item`. That is how typing ends: `ClickAway { item: field; active: field.activeFocus; onAway: field.finish() }`
class ClickAway : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QQuickItem *item READ item WRITE setItem NOTIFY changed)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY changed)
public:
    using QObject::QObject;
    QQuickItem *item() const { return field; }
    void setItem(QQuickItem *i);
    bool active() const { return isActive; }
    void setActive(bool on);
signals:
    void changed();
    /// Comes before the press reaches what lies there.
    void away();
protected:
    bool eventFilter(QObject *object, QEvent *event) override;
private:
    void watch();
    QPointer<QQuickItem> field;
    QPointer<QQuickWindow> window;
    bool isActive = false;
};

} // namespace amvon
