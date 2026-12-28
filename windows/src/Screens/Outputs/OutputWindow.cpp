#include "OutputWindow.h"
#include "Core/Feature.h"
#include "Handover.h"
#include "SystemDisplays.h"
#include <QCoreApplication>
#include <QCursor>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QPointer>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QScreen>
#include <QSettings>
#include <QTimer>
#if __has_include("Screens/NDI/SignalOutput.h")
#include "Screens/NDI/SignalOutput.h"
#endif

namespace amvon {

// MARK: Window
OutputWindow::OutputWindow(const OutputPlan::Item &i) : now(i)
{
    setColor(Qt::black);
    if (covers()) {
        // A tool window has no button in the taskbar and is left out of Alt+Tab.
        setFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::NoDropShadowWindowHint);
        setCursor(Qt::BlankCursor);
        setProperty("_q_showWithoutActivating", true); // whoever types goes on typing
    } else {
        setFlags(Qt::Window);
        setMinimumSize({160, 90});
    }
    new Handover(this);
    // The first picture was shown. Said by the thread that draws.
    connect(this, &QQuickWindow::frameSwapped, this, [this] { if (!isRevealed && surface) { isRevealed = true; native::reveal(this); } }, Qt::QueuedConnection);
}
OutputWindow::~OutputWindow() { delete surface; }
void OutputWindow::open(const OutputPlan::Item &i, bool takesKeys, const OutputEvents &e)
{
    now = i; events = e;
    setTitle(i.title);
    if (covers()) {
        const auto m = native::monitor(now.place.display.id);
        if (m && m->screen) setScreen(m->screen);
    }
    surface = new OutputSurface(now, contentItem());
    order();
    fit();
    // What is on air already should be there from the first frame instead of fading in.
    surface->refresh();
    isRevealed = !covers();
    native::dress(this, covers());
    show();
    if (covers()) {
        order();
        // Some drivers do not draw what cannot be seen: then it is shown as it is.
        QTimer::singleShot(400, this, [this] { if (!isRevealed && surface) { isRevealed = true; native::reveal(this); } });
        if (takesKeys) native::takeKeys(this);
    }
}
void OutputWindow::order()
{
    if (covers()) {
        const auto m = native::monitor(now.place.display.id);
        if (m && m->screen != screen() && m->screen) setScreen(m->screen);
        // Tests have displays that do not exist.
        const QRect all = m ? m->pixels : now.place.display.frame.toRect();
        pixels = geometry::pixels(now.target, all);
        if (m) native::place(this, *pixels); else setGeometry(now.place.frame.toRect());
        return;
    }
    pixels.reset();
    const double w = 960;
    const QRect last = QSettings().value(memory()).toRect();
    bool reachable = false;
    for (auto *s : QGuiApplication::screens()) if (const QRect r = s->availableGeometry() & last; r.width() >= 80 && r.height() >= 40) reachable = true;
    if (last.isValid() && reachable) { setGeometry(last); return; }
    const QSize size(int(w), qRound(w / now.aspect()));
    const auto *s = screen() ? screen() : QGuiApplication::primaryScreen();
    QRect r(QPoint(), size);
    if (s) r.moveCenter(s->availableGeometry().center());
    setGeometry(r);
}
void OutputWindow::update(const OutputPlan::Item &i)
{
    if (i == now) return;
    const auto old = now;
    now = i;
    setTitle(i.title);
    if (surface) surface->setItem(i);
    if (covers() && (old.place != i.place || old.target.frame != i.target.frame)) order();
    fit();
}
void OutputWindow::rest()
{
    if (!surface) return;
    remember();
    events = {};
    pixels.reset();
    hide();
    delete surface; surface = nullptr;
    releaseResources();
}
void OutputWindow::remember() { if (!covers() && isVisible() && windowStates() == Qt::WindowNoState) QSettings().setValue(memory(), geometry()); }
/// The picture has as many units as the window has pixels, also where Windows' scaling does not come out even.
void OutputWindow::fit()
{
    if (!surface) return;
    const double k = effectiveDevicePixelRatio();
    surface->setSize(pixels && k > 0 && handle() && (QSizeF(pixels->size()) / k - QSizeF(size())).toSize().isNull() ? QSizeF(pixels->size()) / k : QSizeF(size()));
}
void OutputWindow::resizeEvent(QResizeEvent *e) { QQuickWindow::resizeEvent(e); fit(); }
void OutputWindow::keyPressEvent(QKeyEvent *e)
{
    const auto key = events.key; // it may take this output away
    if (key && key(*e)) { e->accept(); return; }
    QQuickWindow::keyPressEvent(e);
}
bool OutputWindow::event(QEvent *e)
{
    if (e->type() == QEvent::Close && surface) {
        // Alt+F4 on an output that covers a display turns it off like closing a plain window.
        const auto closed = events.closed;
        e->ignore();
        rest();
        if (closed) closed();
        return true;
    }
    if (e->type() == QEvent::DevicePixelRatioChange) { const bool r = QQuickWindow::event(e); fit(); return r; }
    return QQuickWindow::event(e);
}
bool OutputWindow::nativeEvent(const QByteArray &type, void *message, qintptr *result)
{
    if (native::message(this, message, result, surface ? pixels : std::nullopt, now.aspect())) return true;
    return QQuickWindow::nativeEvent(type, message, result);
}

// MARK: Presenter
namespace {
struct ShownWindow : ShownOutput {
    QPointer<OutputWindow> window;
    explicit ShownWindow(OutputWindow *w) : window(w) {}
    ~ShownWindow() override { if (window) window->rest(); }
    void update(const OutputPlan::Item &i) override { if (window && !window->isResting()) window->update(i); }
    void show(std::optional<TestPattern> p) override { if (window && window->output()) window->output()->setPattern(p); }
};
}
struct SystemPresenter::Private {
    std::vector<std::unique_ptr<OutputWindow>> windows;
    std::vector<std::unique_ptr<QQuickWindow>> labels;
};
SystemPresenter::SystemPresenter() : d(std::make_unique<Private>()) {}
SystemPresenter::~SystemPresenter()
{
#if __has_include("Screens/NDI/SignalOutput.h")
    // Receivers hear at once that the signals are gone.
    SignalSender::waitForAll(1000);
#endif
}
std::unique_ptr<ShownOutput> SystemPresenter::present(const OutputPlan::Item &i, bool takesKeys, const OutputEvents &e)
{
#if __has_include("Screens/NDI/SignalOutput.h")
    if (i.place.kind == OutputPlan::Place::Kind::NDI) return std::make_unique<SignalOutput>(i, AppContext::instance()->sound, e.state);
#endif
    OutputWindow *w = nullptr;
    for (const auto &x : d->windows) if (x->isResting() && x->item().key == i.key && x->item().place.isSameSort(i.place)) w = x.get();
    if (!w) {
        // One that was used for a screen that is not there any more is not kept.
        std::erase_if(d->windows, [&](const auto &x) { return x->isResting() && (x->item().key == i.key || !AppContext::instance()->workspace()->screens.find(x->item().key.screen)); });
        d->windows.push_back(std::make_unique<OutputWindow>(i));
        w = d->windows.back().get();
    }
    w->open(i, takesKeys, e);
    return std::make_unique<ShownWindow>(w);
}
/// Small, and they let clicks through.
void SystemPresenter::label(const QList<DisplayInfo> &displays)
{
    d->labels.clear();
    auto *engine = qobject_cast<QQmlEngine *>(AppContext::instance()->property("engine").value<QObject *>());
    if (displays.isEmpty() || !engine) return;
    QQmlComponent c(engine, QUrl(QStringLiteral("qrc:/qt/qml/Amvon/Screens/IdentifyCard.qml")));
    int n = 0;
    for (const auto &x : displays) {
        auto *card = qobject_cast<QQuickItem *>(c.createWithInitialProperties({{"number", ++n}, {"name", x.name}, {"detail", x.summary()}}));
        if (!card) { for (const auto &e : c.errors()) qWarning().noquote() << e.toString(); return; }
        auto w = std::make_unique<QQuickWindow>();
        w->setFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowTransparentForInput | Qt::WindowDoesNotAcceptFocus);
        w->setColor(Qt::black);
        if (const auto m = native::monitor(x.id); m && m->screen) w->setScreen(m->screen);
        card->setParent(w.get()); card->setParentItem(w->contentItem());
        QRect r(0, 0, int(card->width()), int(card->height()));
        r.moveCenter(x.frame.center().toPoint());
        w->setGeometry(r);
        w->show();
        w->raise();
        d->labels.push_back(std::move(w));
    }
}

} // namespace amvon
