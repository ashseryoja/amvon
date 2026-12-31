#pragma once
#include "Bench.h"
#include "Design/Fonts.h"
#include "MediaAudio/Interface/Desk.h"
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

/// The pages of this module in a window nobody sees, with a mouse and a keyboard of its own.
struct Pages {
    Bench b;
    std::unique_ptr<mediaui::MediaDesk> desk;
    QQmlEngine engine;
    /// Draws into a picture of its own: videos need graphics that stay from one frame to the next.
    QQuickRenderControl control;
    QQuickWindow window{&control};
    std::unique_ptr<QRhiTexture> texture;
    std::unique_ptr<QRhiRenderBuffer> depth;
    std::unique_ptr<QRhiTextureRenderTarget> target;
    std::unique_ptr<QRhiRenderPassDescriptor> pass;
    QStringList warnings;
    std::unique_ptr<QObject> view;
    quint64 time = 1000;

    Pages()
    {
        static const bool ready = [] { Fonts::load(); QAccessible::setActive(true); return true; }(); // buttons say their names only when somebody listens
        Q_UNUSED(ready)
        desk = std::make_unique<mediaui::MediaDesk>(b.engine.get());
        engine.addImageProvider(QStringLiteral("symbol"), new SymbolProvider);
        engine.addImageProvider(QStringLiteral("ground"), new GroundProvider);
        QObject::connect(&engine, &QQmlEngine::warnings, &window, [this](const QList<QQmlError> &l) { for (const auto &e : l) warnings.append(e.toString()); });
        window.setColor(Qt::black);
        if (!control.initialize()) qFatal("no graphics");
    }
    ~Pages() { view.reset(); control.invalidate(); target.reset(); pass.reset(); depth.reset(); texture.reset(); desk.reset(); }
    void prepare(const QSize &size)
    {
        auto *rhi = window.rhi();
        window.setRenderTarget({});
        texture.reset(rhi->newTexture(QRhiTexture::RGBA8, size, 1, QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource));
        depth.reset(rhi->newRenderBuffer(QRhiRenderBuffer::DepthStencil, size, 1));
        if (!texture->create() || !depth->create()) qFatal("no picture");
        target.reset(rhi->newTextureRenderTarget({QRhiColorAttachment(texture.get()), depth.get()}));
        pass.reset(target->newCompatibleRenderPassDescriptor());
        target->setRenderPassDescriptor(pass.get());
        if (!target->create()) qFatal("no target");
        window.setRenderTarget(QQuickRenderTarget::fromRhiRenderTarget(target.get()));
    }
    /// `page`: a page of this module, "DJPanel".
    void open(const QString &page, const QSize &size)
    {
        view.reset();
        if (!texture || texture->pixelSize() != size) prepare(size);
        window.setGeometry({{0, 0}, size});
        window.contentItem()->setSize(size); // a window that is never shown is not told its size
        QQmlComponent c(&engine);
        c.setData(QStringLiteral("import QtQuick\nimport Amvon.Design\nimport Amvon.MediaAudio\nItem { Panel { anchors { fill: parent; margins: 10 } %1 { objectName: \"page\"; anchors.fill: parent } } }").arg(page).toUtf8(), QUrl(QStringLiteral("qrc:/qt/qml/Amvon/MediaAudio/Test.qml")));
        view.reset(c.create());
        for (const auto &e : c.errors()) warnings.append(e.toString());
        auto *i = qobject_cast<QQuickItem *>(view.get());
        if (!i) return;
        i->setParentItem(window.contentItem());
        i->setSize(size);
        QFocusEvent in(QEvent::FocusIn, Qt::ActiveWindowFocusReason);
        QCoreApplication::sendEvent(&window, &in);
        settle();
    }
    QQuickItem *page() const { return view ? view->findChild<QQuickItem *>(QStringLiteral("page")) : nullptr; }
    QImage draw(bool isWanted = false)
    {
        QCoreApplication::processEvents();
        control.polishItems(); control.beginFrame(); control.sync(); control.render();
        QImage image;
        QRhiReadbackResult result;
        if (isWanted) {
            auto *u = window.rhi()->nextResourceUpdateBatch();
            u->readBackTexture({texture.get()}, &result);
            control.commandBuffer()->resourceUpdate(u);
        }
        control.endFrame();
        if (isWanted) { window.rhi()->finish(); image = QImage(reinterpret_cast<const uchar *>(result.data.constData()), result.pixelSize.width(), result.pixelSize.height(), QImage::Format_RGBA8888_Premultiplied).copy(); if (window.rhi()->isYUpInFramebuffer()) image.flip(); }
        QCoreApplication::processEvents();
        return image;
    }
    void settle(int ms = 1) { draw(); QTest::qWait(ms); }
    /// Menus and dialogs fade in and out.
    void fade() { QTest::qWait(260); draw(); }
    /// A picture of the page to look at, when somebody asked for one with AMVON_SHOTS=<folder>.
    void shot(const QString &name) { if (const auto to = qEnvironmentVariable("AMVON_SHOTS"); !to.isEmpty()) { fade(); draw(true).save(to + u'/' + name + QStringLiteral(".png")); } }

    static QString nameOf(QQuickItem *i) { auto *a = QAccessible::queryAccessibleInterface(i); return a ? a->text(QAccessible::Name) : QString(); }
    static void walk(QQuickItem *i, const std::function<void(QQuickItem *)> &f) { if (!i->isVisible()) return; f(i); for (auto *c : i->childItems()) walk(c, f); }
    /// The last one with this name, which lies on top.
    QQuickItem *find(const QString &name, bool isExpected = true) const
    {
        QQuickItem *r = nullptr;
        walk(window.contentItem(), [&](QQuickItem *i) { if (i->width() > 0 && nameOf(i) == name) r = i; });
        if (!r && isExpected) qWarning("nothing is called %s", qPrintable(name));
        return r;
    }
    bool has(const QString &name) const { return find(name, false); }
    /// Whether these words are to be read somewhere.
    bool says(const QString &words) const { bool r = false; walk(window.contentItem(), [&](QQuickItem *i) { r = r || i->property("text").toString() == words; }); return r; }
    QStringList names() const { QStringList l; walk(window.contentItem(), [&](QQuickItem *i) { if (const auto n = nameOf(i); !n.isEmpty()) l.append(n); }); return l; }
    static QPointF centre(QQuickItem *i) { return i->mapToScene(QPointF(i->width() / 2, i->height() / 2)); }
    void mouse(QEvent::Type t, const QPointF &at, Qt::MouseButton b = Qt::LeftButton, Qt::KeyboardModifiers k = {})
    {
        const auto button = t == QEvent::MouseMove ? Qt::NoButton : b;
        QMouseEvent e(t, at, at, at, button, t == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::MouseButtons(b), k, QPointingDevice::primaryPointingDevice());
        e.setTimestamp(time += 40);
        QCoreApplication::sendEvent(&window, &e);
    }
    void click(const QPointF &at, Qt::MouseButton b = Qt::LeftButton, Qt::KeyboardModifiers k = {}) { time += 2000; mouse(QEvent::MouseButtonPress, at, b, k); mouse(QEvent::MouseButtonRelease, at, b, k); settle(); }
    bool click(const QString &name, Qt::MouseButton b = Qt::LeftButton, Qt::KeyboardModifiers k = {}) { auto *i = find(name); if (i) click(centre(i), b, k); return i; }
    void doubleClick(const QString &name)
    {
        auto *i = find(name);
        if (!i) return;
        const auto at = centre(i);
        time += 2000;
        for (const auto t : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease, QEvent::MouseButtonPress, QEvent::MouseButtonDblClick, QEvent::MouseButtonRelease}) mouse(t, at);
        settle();
    }
    /// Something is held over this place.
    void hold(const QMimeData *data, const QPointF &at, Qt::DropAction action = Qt::CopyAction)
    {
        QDragEnterEvent in(at, action, data, Qt::LeftButton, {});
        in.ignore();
        QCoreApplication::sendEvent(&window, &in);
        QDragMoveEvent over(at, action, data, Qt::LeftButton, {});
        over.ignore();
        QCoreApplication::sendEvent(&window, &over);
        settle();
    }
    bool drop(const QMimeData *data, const QPointF &at, Qt::DropAction action = Qt::CopyAction)
    {
        hold(data, at, action);
        QDropEvent e(at, action, data, Qt::LeftButton, {});
        e.ignore();
        QCoreApplication::sendEvent(&window, &e);
        settle();
        return e.isAccepted();
    }
    void key(int k, Qt::KeyboardModifiers mods = {}, const QString &text = {})
    {
        for (const auto t : {QEvent::KeyPress, QEvent::KeyRelease}) { QKeyEvent e(t, k, mods, text); QCoreApplication::sendEvent(&window, &e); }
        settle();
    }
    void type(const QString &s) { for (const auto c : s) key(c.toUpper().unicode(), {}, QString(c)); }
};

} // namespace amvon::tests
