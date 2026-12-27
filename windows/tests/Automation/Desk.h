#pragma once
#include "Automation/AutomationModel.h"
#include "Automation/Interface/WindowKeys.h"
#include "Design/Fonts.h"
#include "Stage.h"
#include <QAccessible>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>

namespace amvon {

/// The whole module, and one of its pages in a window nobody sees, with a mouse and a keyboard of its own.
struct Desk : Stage {
    std::unique_ptr<AutomationModel> model;
    QQmlEngine engine;
    QQuickWindow window;
    QStringList warnings;
    QString copied; ///< what would be in the clipboard, which belongs to the user
    std::unique_ptr<QObject> view;
    QQuickItem *page = nullptr;

    explicit Desk(const QString &root = {}) : Stage(root)
    {
        static const bool ready = [] { Fonts::load(); QAccessible::setActive(true); return true; }(); // buttons say their names only when somebody listens
        Q_UNUSED(ready)
        model = std::make_unique<AutomationModel>(c());
        model->askFirewall = [] { return FirewallState(); };
        engine.addImageProvider(QStringLiteral("symbol"), new SymbolProvider);
        engine.addImageProvider(QStringLiteral("ground"), new GroundProvider);
        QObject::connect(&engine, &QQmlEngine::warnings, &window, [this](const QList<QQmlError> &l) { for (const auto &e : l) warnings.append(e.toString()); });
        WindowKeys::front = [this] { return &window; };
        AutomationModel::toClipboard = [this](const QString &s) { copied = s; };
    }
    ~Desk() { view.reset(); model->finish(); }
    void open(const char *file, const QSize &size = {900, 640})
    {
        view.reset();
        window.setGeometry({{0, 0}, size});
        window.setColor(Qt::black);
        window.contentItem()->setSize(size); // a window that is not shown does not do it, and menus would not find their place
        QQmlComponent component(&engine, QUrl(QStringLiteral("qrc:/qt/qml/Amvon/Automation/") + QString::fromLatin1(file) + QStringLiteral(".qml")));
        view.reset(component.create());
        for (const auto &e : component.errors()) warnings.append(e.toString());
        page = qobject_cast<QQuickItem *>(view.get());
        if (!page) return;
        page->setParentItem(window.contentItem());
        page->setSize(size);
        QFocusEvent in(QEvent::FocusIn, Qt::ActiveWindowFocusReason);
        QCoreApplication::sendEvent(&window, &in);
        settle();
    }
    QImage draw() { QCoreApplication::processEvents(); auto i = window.grabWindow(); QCoreApplication::processEvents(); return i; }
    static QString nameOf(QQuickItem *i) { auto *a = QAccessible::queryAccessibleInterface(i); return a ? a->text(QAccessible::Name) : QString(); }
    static void walk(QQuickItem *i, const std::function<void(QQuickItem *)> &f) { if (!i->isVisible()) return; f(i); for (auto *x : i->childItems()) walk(x, f); }
    QList<QQuickItem *> named(const QString &name) const { QList<QQuickItem *> l; walk(window.contentItem(), [&](QQuickItem *i) { if (i->width() > 0 && nameOf(i) == name) l.append(i); }); return l; }
    /// The last one with this name, which lies on top.
    QQuickItem *find(const QString &name, bool isExpected = true) const
    {
        const auto l = named(name);
        if (l.isEmpty() && isExpected) qWarning("nothing is called %s", qPrintable(name));
        return l.isEmpty() ? nullptr : l.last();
    }
    bool has(const QString &name) const { return find(name, false); }
    /// Whether these words can be read somewhere.
    bool says(const QString &words) const { bool r = false; walk(window.contentItem(), [&](QQuickItem *i) { r = r || i->property("text").toString().contains(words); }); return r; }
    QPointF centre(QQuickItem *i) const { return i->mapToScene(QPointF(i->width() / 2, i->height() / 2)); }
    void mouse(QEvent::Type t, const QPointF &p, Qt::MouseButton b = Qt::LeftButton, Qt::KeyboardModifiers m = {})
    {
        const auto button = t == QEvent::MouseMove ? Qt::NoButton : b;
        QMouseEvent e(t, p, p, p, button, t == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::MouseButtons(b), m, QPointingDevice::primaryPointingDevice());
        e.setTimestamp(time += 40);
        QCoreApplication::sendEvent(&window, &e);
    }
    void click(const QPointF &p, Qt::MouseButton b = Qt::LeftButton, Qt::KeyboardModifiers m = {}) { time += 2000; mouse(QEvent::MouseButtonPress, p, b, m); mouse(QEvent::MouseButtonRelease, p, b, m); settle(); }
    bool click(const QString &name, Qt::MouseButton b = Qt::LeftButton, Qt::KeyboardModifiers m = {}) { auto *i = find(name); if (i) click(centre(i), b, m); return i; }
    void drag(const QPointF &from, const QPointF &by)
    {
        time += 2000;
        mouse(QEvent::MouseButtonPress, from);
        for (int i = 1; i <= 5; ++i) mouse(QEvent::MouseMove, from + by * i / 5.0);
        mouse(QEvent::MouseButtonRelease, from + by);
        settle();
    }
    /// As in the program: the menus are asked first.
    void key(int k, Qt::KeyboardModifiers m = {}, const QString &text = {})
    {
        QKeyEvent press(QEvent::KeyPress, k, m, text), release(QEvent::KeyRelease, k, m, text);
        const auto *i = window.activeFocusItem();
        const bool typing = i && i->property("cursorPosition").isValid();
        if (!c()->ui()->trigger(KeyShortcut(press), typing)) { QCoreApplication::sendEvent(&window, &press); QCoreApplication::sendEvent(&window, &release); }
        settle();
    }
    void type(const QString &s) { for (const auto x : s) { QKeyEvent press(QEvent::KeyPress, 0, {}, QString(x)); QCoreApplication::sendEvent(&window, &press); } settle(); }
    /// Lays everything out, as before a frame.
    void settle() { draw(); QTest::qWait(1); }
    /// Menus and dialogs fade in and out.
    void fade() { QTest::qWait(260); draw(); }
    quint64 time = 1000;
};

} // namespace amvon
