#pragma once
#include "Room.h"
#include "Design/Fonts.h"
#include <QAccessible>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <functional>
#include <memory>

namespace amvon::tests {

/// The window “Screens” in a window nobody sees, with a mouse and a keyboard of its own.
struct Desk {
    Room r;
    QQmlEngine engine;
    QQuickWindow window;
    QStringList warnings;
    std::unique_ptr<QObject> view;
    QQuickItem *page = nullptr;

    explicit Desk(const QString &section = QStringLiteral("screens"), const std::function<void(Room &)> &prepare = {}, const QSize &size = {984, 632})
    {
        static const bool ready = [] { Fonts::load(); QAccessible::setActive(true); return true; }(); // buttons say their names only when somebody listens
        Q_UNUSED(ready)
        if (prepare) prepare(r);
        r.settle();
        r.model.setSection(section);
        engine.addImageProvider(QStringLiteral("symbol"), new SymbolProvider);
        engine.addImageProvider(QStringLiteral("ground"), new GroundProvider);
        QObject::connect(&engine, &QQmlEngine::warnings, &window, [this](const QList<QQmlError> &l) { for (const auto &e : l) warnings.append(e.toString()); });
        window.setGeometry(QRect(QPoint(), size));
        window.contentItem()->setSize(size); // a window that is never shown is not told its size
        window.setColor(QColor(13, 13, 13));
        QQmlComponent c(&engine, QUrl(QStringLiteral("qrc:/qt/qml/Amvon/Screens/ScreensWindow.qml")));
        view.reset(c.create());
        for (const auto &e : c.errors()) warnings.append(e.toString());
        page = qobject_cast<QQuickItem *>(view.get());
        if (!page) return;
        page->setParentItem(window.contentItem());
        page->setSize(size);
        QFocusEvent in(QEvent::FocusIn, Qt::ActiveWindowFocusReason);
        QCoreApplication::sendEvent(&window, &in);
        page->forceActiveFocus();
        draw();
    }
    /// Lays everything out, as before a frame.
    QImage draw() { QCoreApplication::processEvents(); auto i = window.grabWindow(); QCoreApplication::processEvents(); return i; }
    static QString nameOf(QQuickItem *i) { auto *a = QAccessible::queryAccessibleInterface(i); return a ? a->text(QAccessible::Name) : QString(); }
    static void walk(QQuickItem *i, const std::function<void(QQuickItem *)> &f) { if (!i->isVisible()) return; f(i); for (auto *c : i->childItems()) walk(c, f); }
    QList<QQuickItem *> visible() const { QList<QQuickItem *> l; walk(window.contentItem(), [&](QQuickItem *i) { l.append(i); }); return l; }
    /// The last one with this name, which lies on top.
    QQuickItem *find(const QString &name) const { QQuickItem *r = nullptr; for (auto *i : visible()) if (nameOf(i) == name && i->width() > 0) r = i; if (!r) qWarning("nothing is called %s", qPrintable(name)); return r; }
    QPointF centre(QQuickItem *i) const { return i->mapToScene(QPointF(i->width() / 2, i->height() / 2)); }
    void mouse(QEvent::Type t, const QPointF &p, Qt::MouseButton b = Qt::LeftButton, Qt::KeyboardModifiers m = {})
    {
        const auto button = t == QEvent::MouseMove ? Qt::NoButton : b;
        QMouseEvent e(t, p, p, p, button, t == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::MouseButtons(b), m, QPointingDevice::primaryPointingDevice());
        e.setTimestamp(time += 40);
        QCoreApplication::sendEvent(&window, &e);
    }
    void click(const QPointF &p, Qt::MouseButton b = Qt::LeftButton) { time += 2000; mouse(QEvent::MouseButtonPress, p, b); mouse(QEvent::MouseButtonRelease, p, b); settle(); }
    bool click(const QString &name, Qt::MouseButton b = Qt::LeftButton) { auto *i = find(name); if (i) click(centre(i), b); return i; }
    void drag(const QPointF &from, const QPointF &by, Qt::KeyboardModifiers m = {})
    {
        time += 2000;
        mouse(QEvent::MouseButtonPress, from, Qt::LeftButton, m);
        for (int i = 1; i <= 5; ++i) mouse(QEvent::MouseMove, from + by * i / 5.0, Qt::LeftButton, m);
        mouse(QEvent::MouseButtonRelease, from + by, Qt::LeftButton, m);
        settle();
    }
    void key(int k, Qt::KeyboardModifiers m = {}, const QString &text = {})
    {
        for (const auto t : {QEvent::KeyPress, QEvent::KeyRelease}) { QKeyEvent e(t, k, m, text); QCoreApplication::sendEvent(&window, &e); }
        settle();
    }
    void type(const QString &s) { for (const auto c : s) key(0, {}, QString(c)); }
    /// Menus and dialogs fade in and out.
    void settle() { draw(); QTest::qWait(1); }
    void fade() { QTest::qWait(260); draw(); }
    quint64 time = 1000;
};

} // namespace amvon::tests
