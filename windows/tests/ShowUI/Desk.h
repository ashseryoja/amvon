#pragma once
#include "Sample.h"
#include "Design/Fonts.h"
#include "ShowUI/Module.h"
#include <QAccessible>
#include <QMimeData>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickRenderControl>
#include <QQuickRenderTarget>
#include <QQuickWindow>
#include <rhi/qrhi.h>

namespace amvon::tests {

/// Draws a window into a picture nobody looks at, step by step, so that every step can be timed.
struct Easel {
    QQuickRenderControl control;
    std::unique_ptr<QRhiTexture> texture;
    std::unique_ptr<QRhiRenderBuffer> depth;
    std::unique_ptr<QRhiTextureRenderTarget> target;
    std::unique_ptr<QRhiRenderPassDescriptor> pass;
    bool begin(QQuickWindow &w, const QSize &size)
    {
        if (!control.initialize()) return false;
        auto *rhi = w.rhi();
        texture.reset(rhi->newTexture(QRhiTexture::RGBA8, size, 1, QRhiTexture::RenderTarget));
        depth.reset(rhi->newRenderBuffer(QRhiRenderBuffer::DepthStencil, size, 1));
        if (!texture->create() || !depth->create()) return false;
        target.reset(rhi->newTextureRenderTarget({QRhiColorAttachment(texture.get()), depth.get()}));
        pass.reset(target->newCompatibleRenderPassDescriptor());
        target->setRenderPassDescriptor(pass.get());
        if (!target->create()) return false;
        w.setRenderTarget(QQuickRenderTarget::fromRhiRenderTarget(target.get()));
        return true;
    }
    /// What the main thread does for a frame.
    void prepare() { control.polishItems(); control.beginFrame(); control.sync(); }
    /// What the thread that draws does.
    void draw() { control.render(); control.endFrame(); }
    void end() { control.invalidate(); target.reset(); pass.reset(); depth.reset(); texture.reset(); }
};

/// The pages of this module in a window nobody sees, with a mouse and a keyboard of its own.
struct Desk {
    Place p{false};
    std::unique_ptr<FeatureModule> module = makeShowUI();
    QQmlEngine engine;
    Easel *easel;
    QQuickWindow window;
    QStringList warnings;
    std::unique_ptr<QObject> view;
    ShowModel *m = nullptr;

    /// `page`: QML that fills the window, with the pages of this module at hand.
    explicit Desk(const QByteArray &page, const QSize &size, const std::function<void(AppContext &)> &prepare = {}, Easel *on = nullptr) : easel(on), window(on ? &on->control : nullptr)
    {
        static const bool ready = [] { Fonts::load(); QAccessible::setActive(true); return true; }(); // buttons say their names only when somebody listens
        Q_UNUSED(ready)
        if (prepare) prepare(p.context);
        module->activate(&p.context);
        m = ShowModel::instance();
        engine.addImageProvider(QStringLiteral("symbol"), new SymbolProvider);
        engine.addImageProvider(QStringLiteral("ground"), new GroundProvider);
        QObject::connect(&engine, &QQmlEngine::warnings, &window, [this](const QList<QQmlError> &l) { for (const auto &e : l) warnings.append(e.toString()); });
        window.setGeometry({{0, 0}, size});
        window.contentItem()->setSize(size); // a window that is never shown is not told its size
        window.setColor(Qt::black);
        if (easel && !easel->begin(window, size)) qFatal("no graphics");
        show(page);
        QFocusEvent in(QEvent::FocusIn, Qt::ActiveWindowFocusReason);
        QCoreApplication::sendEvent(&window, &in);
        settle();
    }
    ~Desk() { view.reset(); if (easel) easel->end(); module->finish(); module.reset(); }
    void show(const QByteArray &page)
    {
        view.reset();
        QQmlComponent c(&engine);
        c.setData("import QtQuick\nimport QtQuick.Layouts\nimport Amvon.Core\nimport Amvon.Design\nimport Amvon.ShowUI\n" + page, QUrl(QStringLiteral("qrc:/qt/qml/Amvon/ShowUI/Test.qml")));
        view.reset(c.create());
        for (const auto &e : c.errors()) warnings.append(e.toString());
        auto *i = qobject_cast<QQuickItem *>(view.get());
        if (!i) return;
        i->setParentItem(window.contentItem());
        i->setSize(window.contentItem()->size());
        m->takeKeys();
    }
    /// The main window as the shell lays it out.
    static QByteArray whole()
    {
        return "Item {\n RowLayout { anchors { fill: parent; margins: 10 } spacing: 10\n"
               "  Panel { Layout.preferredWidth: 280; Layout.fillHeight: true; Sidebar { anchors.fill: parent } }\n"
               "  Panel { Layout.fillWidth: true; Layout.fillHeight: true; ShowMode { anchors.fill: parent; focus: true } }\n"
               "  Panel { Layout.preferredWidth: 320; Layout.alignment: Qt.AlignTop; implicitHeight: preview.implicitHeight; PreviewPanel { id: preview; width: parent.width } } } }";
    }
    static QByteArray panel(const QByteArray &page) { return "Item { Panel { anchors { fill: parent; margins: 10 } " + page + " } }"; }

    QImage draw()
    {
        QCoreApplication::processEvents();
        if (easel) { easel->prepare(); easel->draw(); QCoreApplication::processEvents(); return {}; }
        auto i = window.grabWindow();
        QCoreApplication::processEvents();
        return i;
    }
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
    /// The first item of a QML type: "SlideBoard".
    QQuickItem *part(const char *name) const { for (auto *i : visible()) if (QByteArray(i->metaObject()->className()).startsWith(QByteArray(name) + "_QMLTYPE")) return i; return nullptr; }
    static QPointF centre(QQuickItem *i) { return i->mapToScene(QPointF(i->width() / 2, i->height() / 2)); }
    /// The middle of the picture of a slide.
    QPointF slide(int row) const
    {
        QVariant r;
        QMetaObject::invokeMethod(part("SlideBoard"), "pictureOf", Q_RETURN_ARG(QVariant, r), Q_ARG(QVariant, row));
        return r.toRectF().center();
    }
    void mouse(QEvent::Type t, const QPointF &at, Qt::MouseButton b = Qt::LeftButton, Qt::KeyboardModifiers k = {})
    {
        const auto button = t == QEvent::MouseMove ? Qt::NoButton : b;
        QMouseEvent e(t, at, at, at, button, t == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::MouseButtons(b), k, QPointingDevice::primaryPointingDevice());
        e.setTimestamp(time += 40);
        QCoreApplication::sendEvent(&window, &e);
    }
    void click(const QPointF &at, Qt::MouseButton b = Qt::LeftButton, Qt::KeyboardModifiers k = {}) { time += 2000; mouse(QEvent::MouseButtonPress, at, b, k); mouse(QEvent::MouseButtonRelease, at, b, k); settle(); }
    bool click(const QString &name, Qt::MouseButton b = Qt::LeftButton) { auto *i = find(name); if (i) click(centre(i), b); return i; }
    /// Draws a frame, or moves a handle.
    void pull(const QPointF &from, const QPointF &to, Qt::KeyboardModifiers k = {})
    {
        time += 2000;
        mouse(QEvent::MouseButtonPress, from, Qt::LeftButton, k);
        for (int i = 1; i <= 5; ++i) mouse(QEvent::MouseMove, from + (to - from) * i / 5.0, Qt::LeftButton, k);
        mouse(QEvent::MouseButtonRelease, to, Qt::LeftButton, k);
        settle();
    }
    /// What the system does when something is dragged over the window and dropped: `action` is all the other side allows. Returns whether it was taken.
    bool drop(const QMimeData *data, const QPointF &at, Qt::DropAction action = Qt::MoveAction, bool stopsBefore = false)
    {
        QDragEnterEvent in(at, action, data, Qt::LeftButton, {});
        in.ignore();
        QCoreApplication::sendEvent(&window, &in);
        QDragMoveEvent over(at, action, data, Qt::LeftButton, {});
        over.ignore();
        QCoreApplication::sendEvent(&window, &over);
        settle();
        if (stopsBefore) return over.isAccepted();
        QDropEvent e(at, action, data, Qt::LeftButton, {});
        e.ignore();
        QCoreApplication::sendEvent(&window, &e);
        settle();
        return e.isAccepted();
    }
    void leave() { QDragLeaveEvent e; QCoreApplication::sendEvent(&window, &e); settle(); }
    void key(int k, Qt::KeyboardModifiers mods = {}, const QString &text = {})
    {
        for (const auto t : {QEvent::KeyPress, QEvent::KeyRelease}) { QKeyEvent e(t, k, mods, text); QCoreApplication::sendEvent(&window, &e); }
        settle();
    }
    void type(const QString &s) { for (const auto c : s) key(c.toUpper().unicode(), {}, QString(c)); }
    void settle(int ms = 1) { draw(); QTest::qWait(ms); }
    /// Menus and dialogs fade in and out.
    void fade() { QTest::qWait(260); draw(); }
    quint64 time = 1000;
};

} // namespace amvon::tests
