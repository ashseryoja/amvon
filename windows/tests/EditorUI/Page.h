#pragma once
#include "Desk.h"
#include "Design/Fonts.h"
#include <QAccessible>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickWindow>
#include <memory>

/// A page of the editor in a window nobody sees, with a mouse and a keyboard of its own.
struct Page {
    QQmlEngine engine;
    QQuickWindow window;
    QStringList warnings;
    std::unique_ptr<QObject> view;
    QQuickItem *page = nullptr;
    quint64 time = 1000;

    explicit Page(const QString &file, const QVariantMap &properties = {}, const QSize &size = {1280, 760})
    {
        static const bool ready = [] { Fonts::load(); QAccessible::setActive(true); return true; }(); // buttons say their names only when somebody listens
        Q_UNUSED(ready)
        engine.addImageProvider(QStringLiteral("symbol"), new SymbolProvider);
        engine.addImageProvider(QStringLiteral("ground"), new GroundProvider);
        QObject::connect(&engine, &QQmlEngine::warnings, &window, [this](const QList<QQmlError> &l) { for (const auto &e : l) warnings.append(e.toString()); });
        window.setGeometry(QRect(QPoint(), size));
        window.contentItem()->setSize(size); // a window that is never shown is not told its size
        window.setColor(QColor(13, 13, 13));
        QQmlComponent c(&engine, QUrl(QStringLiteral("qrc:/qt/qml/Amvon/EditorUI/") + file + QStringLiteral(".qml")));
        view.reset(c.createWithInitialProperties(properties));
        for (const auto &e : c.errors()) warnings.append(e.toString());
        page = qobject_cast<QQuickItem *>(view.get());
        if (!page) return;
        page->setParentItem(window.contentItem());
        if (page->width() <= 0 || properties.isEmpty()) page->setSize(size);
        QFocusEvent in(QEvent::FocusIn, Qt::ActiveWindowFocusReason);
        QCoreApplication::sendEvent(&window, &in);
        page->forceActiveFocus();
        settle();
    }
    ~Page() { view.reset(); }
    template<class T> T *part() const { const auto l = page->findChildren<T *>(); return l.isEmpty() ? nullptr : l.first(); }
    /// Lays everything out, as before a frame.
    QImage draw() { QCoreApplication::processEvents(); auto i = window.grabWindow(); QCoreApplication::processEvents(); return i; }
    void settle() { draw(); QTest::qWait(1); }
    /// Menus and popovers fade in and out.
    void fade() { QTest::qWait(260); draw(); }
    /// Into the folder $AMVON_PICTURES, when there is one.
    void picture(const QString &name)
    {
        const QString to = qEnvironmentVariable("AMVON_PICTURES");
        if (to.isEmpty()) return;
        settle(); QTest::qWait(250); // pictures of slides are drawn on other threads
        draw().save(to + u'/' + name + QStringLiteral(".png"));
    }
    static QString nameOf(QQuickItem *i) { auto *a = QAccessible::queryAccessibleInterface(i); return a ? a->text(QAccessible::Name) : QString(); }
    static void walk(QQuickItem *i, const std::function<void(QQuickItem *)> &f) { if (!i->isVisible() || i->opacity() == 0) return; f(i); for (auto *c : i->childItems()) walk(c, f); }
    QList<QQuickItem *> visible() const { QList<QQuickItem *> l; walk(window.contentItem(), [&](QQuickItem *i) { l.append(i); }); return l; }
    bool has(const QString &name) const { const auto l = visible(); return std::any_of(l.cbegin(), l.cend(), [&](QQuickItem *i) { return i->width() > 0 && nameOf(i) == name; }); }
    bool says(const QString &words) const { const auto l = visible(); return std::any_of(l.cbegin(), l.cend(), [&](QQuickItem *i) { return i->property("text").toString() == words; }); }
    /// The last one with this name, which lies on top.
    QQuickItem *find(const QString &name) const { QQuickItem *r = nullptr; for (auto *i : visible()) if (i->width() > 0 && nameOf(i) == name) r = i; if (!r) qWarning("nothing is called %s", qPrintable(name)); return r; }
    QPointF centre(QQuickItem *i) const { return i->mapToScene(QPointF(i->width() / 2, i->height() / 2)); }
    /// Goes through the whole program like a real one, so it knows that a button is down.
    void mouse(QEvent::Type t, const QPointF &p, Qt::MouseButton b = Qt::LeftButton, Qt::KeyboardModifiers m = {})
    {
        if (t == QEvent::MouseButtonPress) held |= b; else if (t == QEvent::MouseButtonRelease) held &= ~Qt::MouseButtons(b);
        qt_handleMouseEvent(&window, p, p, held, t == QEvent::MouseMove ? Qt::NoButton : b, t, m, int(time += 40));
        QCoreApplication::processEvents();
    }
    Qt::MouseButtons held;
    /// For looking into a test that fails: everything under a point.
    void who(const QPointF &p) const { for (auto *i : visible()) if (i->contains(i->mapFromScene(p)) && i->width() > 0) qWarning("%s '%s' %gx%g z%g", i->metaObject()->className(), qPrintable(nameOf(i)), i->width(), i->height(), i->z()); }
    void click(const QPointF &p, Qt::MouseButton b = Qt::LeftButton, Qt::KeyboardModifiers m = {}) { time += 2000; mouse(QEvent::MouseButtonPress, p, b, m); mouse(QEvent::MouseButtonRelease, p, b, m); settle(); }
    bool click(const QString &name, Qt::MouseButton b = Qt::LeftButton) { auto *i = find(name); if (i) click(centre(i), b); return i; }
    void drag(const QPointF &from, const QPointF &by, Qt::KeyboardModifiers m = {})
    {
        time += 2000;
        mouse(QEvent::MouseButtonPress, from, Qt::LeftButton, m);
        for (int i = 1; i <= 5; ++i) { mouse(QEvent::MouseMove, from + by * i / 5.0, Qt::LeftButton, m); draw(); }
        mouse(QEvent::MouseButtonRelease, from + by, Qt::LeftButton, m);
        settle(); QTest::qWait(60); settle(); // the step is written down a moment after the button is let go
    }
    void key(int k, Qt::KeyboardModifiers m = {}, const QString &text = {})
    {
        for (const auto t : {QEvent::KeyPress, QEvent::KeyRelease}) { QKeyEvent e(t, k, m, text); QCoreApplication::sendEvent(&window, &e); }
        settle();
    }
    void type(const QString &s) { for (const auto c : s) key(0, {}, QString(c)); }
    /// Replaces what a field says and leaves it.
    bool write(const QString &field, const QString &words)
    {
        auto *i = find(field);
        if (!i) return false;
        i->forceActiveFocus();
        QMetaObject::invokeMethod(i, "selectAll");
        type(words); key(Qt::Key_Return, {}, QStringLiteral("\r"));
        return true;
    }
    /// What nobody should have to see: words of ours cut off, things reached by keyboard without a name, warnings of QML.
    QString complaint() const
    {
        if (!warnings.isEmpty()) return warnings.join(u'\n');
        for (auto *i : visible()) {
            const auto at = centre(i);
            if (i->activeFocusOnTab() && i->isEnabled() && nameOf(i).isEmpty()) return QStringLiteral("no name: %1 at %2, %3").arg(QString::fromLatin1(i->metaObject()->className())).arg(at.x()).arg(at.y());
            if (i->property("truncated").toBool() && i->property("elide").toInt() != Qt::ElideMiddle) return QStringLiteral("cut off: %1, %2 of %3").arg(i->property("text").toString()).arg(i->width()).arg(i->implicitWidth());
        }
        return {};
    }
};
#define NO_COMPLAINTS(page) QVERIFY2((page).complaint().isEmpty(), qPrintable((page).complaint()))
