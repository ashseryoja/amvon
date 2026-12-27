#pragma once
#include <QColor>
#include <QImage>
#include <QJSValue>
#include <QObject>
#include <QPointer>
#include <QRasterWindow>
#include <QVariant>
#include <qqmlregistration.h>

// What the popovers for colours and fonts offer.

namespace amvon::editor {

/// In QML: `Colors.basic`. Colours that are not among them are remembered with the recent ones of the program.
class Colors : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantList basic READ basic CONSTANT)
public:
    using QObject::QObject;
    static QVariantList basic();
    /// False for the ones that are always there.
    Q_INVOKABLE static bool isOwn(const QColor &c);
};

/// In QML: `FontList.all`, `FontList.recent()`.
class FontList : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QStringList all READ all CONSTANT)
public:
    using QObject::QObject;
    static QStringList all();
    Q_INVOKABLE static QStringList recent();
    /// [{name, section}]: those chosen lately first, then all; only those with the words when something is looked for.
    Q_INVOKABLE static QVariantList find(const QString &words);
};

/// Takes a colour from anywhere on the screen. `Eyedropper.pick(c => …)`: a click takes it, Esc leaves it.
/// The screens stand still for that moment, and a window of ours shows them with a magnifying glass. Screens an output lies on are left alone: what the audience sees never changes.
class Eyedropper : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
public:
    using QObject::QObject;
    ~Eyedropper() override { finish({}); }
    Q_INVOKABLE void pick(const QJSValue &then);
    void finish(const QColor &c);
private:
    QList<QPointer<QWindow>> windows;
    QJSValue then;
};
/// One screen under the magnifying glass.
class ScreenStill : public QRasterWindow {
    Q_OBJECT
public:
    ScreenStill(QScreen *screen, const QImage &image, Eyedropper *owner);
    /// The colour under a point of the window.
    QColor at(const QPointF &p) const;
    static void paintGlass(QPainter *p, const QImage &image, const QPointF &at, double density);
protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    bool event(QEvent *event) override;
private:
    QImage still;
    Eyedropper *owner;
    QPointF pointer;
    bool isInside = false;
};

} // namespace amvon::editor
