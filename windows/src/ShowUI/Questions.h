#pragma once
#include "Core/Feature.h"
#include "Sheet.h"

namespace amvon {

/// The small questions of this module, one at a time, on a sheet over the main window. In QML: `Show.questions`.
class Questions : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    /// {kind, title, text, button, hint, isAlert, key}, or nothing.
    Q_PROPERTY(QVariantMap sheet READ sheetMap NOTIFY changed)
public:
    explicit Questions(AppContext *c, QObject *parent = nullptr) : QObject(parent), context(c) {}
    void present(const Sheet &s);
    void report(const QString &error) { present(Sheet::alert(QStringLiteral("That did not work"), error)); }
    const Sheet &sheet() const { return question; }
    QVariantMap sheetMap() const;
    /// The button of the sheet: a name, a key, or nothing.
    Q_INVOKABLE void answer(const QVariant &value = {});
    Q_INVOKABLE void dismiss();
signals:
    void changed();
private:
    AppContext *context;
    Sheet question;
};

} // namespace amvon
