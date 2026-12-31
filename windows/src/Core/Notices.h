#pragma once
#include <QObject>
#include <QVariantMap>
#include <functional>
#include <qqmlregistration.h>

namespace amvon {

/// One message for the operator, shown by the shell at the foot of the window. It never moves anything else and never appears on an output.
class Notices : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    /// {id, text, isError, button}, or nothing.
    Q_PROPERTY(QVariantMap current READ current NOTIFY changed)
public:
    using QObject::QObject;
    struct Notice { int id = 0; QString text; bool isError = true; QString button; std::function<void()> action; };
    /// Goes away by itself: an error after a while, good news sooner. `button` offers the way out, such as finding a missing file. Returns its number.
    int post(const QString &text, bool isError = true, const QString &button = {}, std::function<void()> action = {});
    const std::optional<Notice> &now() const { return shown; }
    QVariantMap current() const;
    /// Does what the message offers, and closes it.
    Q_INVOKABLE void act();
    Q_INVOKABLE void dismiss();
    /// Closes this one, if it is still there.
    void dismiss(int id) { if (shown && shown->id == id) dismiss(); }
signals:
    void changed();
private:
    std::optional<Notice> shown;
    int last = 0;
};

} // namespace amvon
