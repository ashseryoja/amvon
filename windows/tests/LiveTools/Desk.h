#pragma once
#include "Bench.h"
#include "Design/Fonts.h"
#include <QAccessible>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>

namespace amvon {

/// One page of this module in a window nobody sees, with a mouse and a keyboard of its own.
struct Desk {
    Bench b;
    QQmlEngine engine;
    QQuickWindow window;
    QStringList warnings;
    std::unique_ptr<QObject> view;
    QQuickItem *page = nullptr;

    explicit Desk(const QString &file, const QSize &size = {340, 620}, const std::function<void(Bench &)> &prepare = {}, const QString &root = {}) : b(FakeClock(), root)
    {
        static const bool ready = [] { Fonts::load(); QAccessible::setActive(true); return true; }(); // buttons say their names only when somebody listens
        Q_UNUSED(ready)
        if (prepare) prepare(b);
        engine.addImageProvider(QStringLiteral("symbol"), new SymbolProvider);
        engine.addImageProvider(QStringLiteral("ground"), new GroundProvider);
        QObject::connect(&engine, &QQmlEngine::warnings, &window, [this](const QList<QQmlError> &l) { for (const auto &e : l) warnings.append(e.toString()); });
        window.setGeometry({{0, 0}, size});
        window.setColor(Qt::black);
        window.contentItem()->setSize(size); // a window that is not shown does not do it, and menus would not find their place
        QQmlComponent c(&engine, QUrl(QStringLiteral("qrc:/qt/qml/Amvon/LiveTools/") + file + QStringLiteral(".qml")));
        view.reset(c.create());
        for (const auto &e : c.errors()) warnings.append(e.toString());
        page = qobject_cast<QQuickItem *>(view.get());
        if (!page) return;
        page->setParentItem(window.contentItem());
        page->setSize(size);
        QFocusEvent in(QEvent::FocusIn, Qt::ActiveWindowFocusReason);
        QCoreApplication::sendEvent(&window, &in);
        page->forceActiveFocus();
        settle();
    }
    /// Lays everything out, as before a frame.
    QImage draw() { QCoreApplication::processEvents(); auto i = window.grabWindow(); QCoreApplication::processEvents(); return i; }
    static QString nameOf(QQuickItem *i) { auto *a = QAccessible::queryAccessibleInterface(i); return a ? a->text(QAccessible::Name) : QString(); }
    static void walk(QQuickItem *i, const std::function<void(QQuickItem *)> &f) { if (!i->isVisible()) return; f(i); for (auto *c : i->childItems()) walk(c, f); }
    QList<QQuickItem *> visible() const { QList<QQuickItem *> l; walk(window.contentItem(), [&](QQuickItem *i) { l.append(i); }); return l; }
    /// The last one with this name, which lies on top.
    QQuickItem *find(const QString &name, bool isExpected = true) const
    {
        QQuickItem *r = nullptr;
        for (auto *i : visible()) if (i->width() > 0 && nameOf(i) == name) r = i;
        if (!r && isExpected) qWarning("nothing is called %s", qPrintable(name));
        return r;
    }
    bool has(const QString &name) const { return find(name, false); }
    QPointF centre(QQuickItem *i) const { return i->mapToScene(QPointF(i->width() / 2, i->height() / 2)); }
    void mouse(QEvent::Type t, const QPointF &p, Qt::MouseButton b = Qt::LeftButton)
    {
        const auto button = t == QEvent::MouseMove ? Qt::NoButton : b;
        QMouseEvent e(t, p, p, p, button, t == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::MouseButtons(b), {}, QPointingDevice::primaryPointingDevice());
        e.setTimestamp(time += 40);
        QCoreApplication::sendEvent(&window, &e);
    }
    void click(const QPointF &p, Qt::MouseButton b = Qt::LeftButton) { time += 2000; mouse(QEvent::MouseButtonPress, p, b); mouse(QEvent::MouseButtonRelease, p, b); settle(); }
    bool click(const QString &name, Qt::MouseButton b = Qt::LeftButton) { auto *i = find(name); if (i) click(centre(i), b); return i; }
    void drag(const QPointF &from, const QPointF &by)
    {
        time += 2000;
        mouse(QEvent::MouseButtonPress, from);
        for (int i = 1; i <= 5; ++i) mouse(QEvent::MouseMove, from + by * i / 5.0);
        mouse(QEvent::MouseButtonRelease, from + by);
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

} // namespace amvon
