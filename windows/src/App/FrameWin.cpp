#include "System.h"
#include <QAbstractNativeEventFilter>
#include <QCoreApplication>
#include <QHash>
#include <QMargins>
#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScreen>
#include <QTimer>
#include <windows.h>
#include <shellapi.h>
#include <windowsx.h>

// Our windows draw up to their upper edge, with our own bar and buttons there. For Windows they stay ordinary windows with a title: shadow, round corners, snapping, the
// system menu and the animations are its own. Three things are answered here: how large the drawn part is, what lies under the pointer, and the button with the layouts of Windows 11.
namespace amvon::platform {

class Frames : public QAbstractNativeEventFilter {
public:
    struct Frame { QPointer<QQuickWindow> window; QPointer<QQuickItem> maximize; bool pressed = false; };
    QHash<HWND, Frame> all;

    static int border(HWND h) { const UINT dpi = GetDpiForWindow(h); return GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi); }
    /// A taskbar that hides itself comes back only if a maximized window leaves it a line of pixels.
    static void leaveTaskbar(HWND h, RECT &r)
    {
        APPBARDATA d{};
        d.cbSize = sizeof d;
        if (!(SHAppBarMessage(ABM_GETSTATE, &d) & ABS_AUTOHIDE)) return;
        MONITORINFO m{};
        m.cbSize = sizeof m;
        if (!GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &m)) return;
        for (UINT edge : {ABE_BOTTOM, ABE_TOP, ABE_LEFT, ABE_RIGHT}) {
            d.uEdge = edge;
            d.rc = m.rcMonitor;
            if (!SHAppBarMessage(ABM_GETAUTOHIDEBAREX, &d)) continue;
            if (edge == ABE_BOTTOM) r.bottom -= 2; else if (edge == ABE_TOP) r.top += 2; else if (edge == ABE_LEFT) r.left += 2; else r.right -= 2;
            return;
        }
    }
    static bool over(const Frame &f, HWND h, POINT p)
    {
        if (!f.maximize || !f.maximize->isVisible()) return false;
        ScreenToClient(h, &p);
        const qreal scale = f.window->devicePixelRatio();
        return f.maximize->contains(f.maximize->mapFromScene(QPointF(p.x / scale, p.y / scale)));
    }
    static void show(Frame &f, bool hovered, bool down) { if (f.maximize) { f.maximize->setProperty("over", hovered); f.maximize->setProperty("held", down); } f.pressed = down; }

    bool nativeEventFilter(const QByteArray &, void *message, qintptr *result) override
    {
        const MSG &m = *static_cast<MSG *>(message);
        const auto i = all.find(m.hwnd);
        if (i == all.end()) return false;
        Frame &f = *i;
        if (!f.window) { all.erase(i); return false; }
        switch (m.message) {
        case WM_NCCALCSIZE: {
            if (!m.wParam) return false;
            RECT &r = reinterpret_cast<NCCALCSIZE_PARAMS *>(m.lParam)->rgrc[0];
            const LONG top = r.top;
            if (const LRESULT other = DefWindowProcW(m.hwnd, m.message, m.wParam, m.lParam)) { *result = other; return true; }
            r.top = top;
            // A maximized window is larger than the monitor by its borders.
            if (IsZoomed(m.hwnd)) { r.top += border(m.hwnd); leaveTaskbar(m.hwnd, r); }
            *result = 0;
            return true;
        }
        case WM_NCHITTEST: {
            const LRESULT theirs = DefWindowProcW(m.hwnd, m.message, m.wParam, m.lParam);
            *result = theirs;
            if (theirs != HTCLIENT) return true;
            const POINT p{GET_X_LPARAM(m.lParam), GET_Y_LPARAM(m.lParam)};
            RECT r;
            GetWindowRect(m.hwnd, &r);
            const int b = border(m.hwnd);
            const bool button = over(f, m.hwnd, p);
            if (!IsZoomed(m.hwnd) && p.y < r.top + (button ? b / 2 : b)) *result = p.x < r.left + 2 * b ? HTTOPLEFT : p.x >= r.right - 2 * b ? HTTOPRIGHT : HTTOP;
            else if (button) *result = HTMAXBUTTON;
            return true;
        }
        case WM_NCMOUSEMOVE: {
            const bool on = m.wParam == HTMAXBUTTON;
            show(f, on, on && f.pressed);
            if (!on) return false;
            TRACKMOUSEEVENT t{sizeof t, TME_LEAVE | TME_NONCLIENT, m.hwnd, 0};
            TrackMouseEvent(&t);
            return false;
        }
        case WM_NCMOUSELEAVE:
        case WM_MOUSEMOVE:
            if (f.maximize && f.maximize->property("over").toBool()) show(f, false, false);
            return false;
        case WM_NCLBUTTONDOWN:
        case WM_NCLBUTTONDBLCLK:
            if (m.wParam != HTMAXBUTTON) return false;
            show(f, true, true);
            *result = 0;
            return true;
        case WM_NCLBUTTONUP:
            if (m.wParam != HTMAXBUTTON) return false;
            if (f.pressed) PostMessageW(m.hwnd, WM_SYSCOMMAND, IsZoomed(m.hwnd) ? SC_RESTORE : SC_MAXIMIZE, 0);
            show(f, false, false);
            *result = 0;
            return true;
        default: return false;
        }
    }
};
static Frames *frames = nullptr;

void frame(QQuickWindow *w)
{
    // Qt reads this when it makes the window, and counts with it from then on, also when the scaling changes.
    HDC screen = GetDC(nullptr);
    const UINT dpi = w->screen() ? UINT(qRound(w->screen()->devicePixelRatio() * 96)) : UINT(GetDeviceCaps(screen, LOGPIXELSY));
    ReleaseDC(nullptr, screen);
    const int top = GetSystemMetricsForDpi(SM_CYCAPTION, dpi) + GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
    w->setProperty("_q_windowsCustomMargins", QVariant::fromValue(QMargins(0, -top, 0, 0)));
    if (!frames) { frames = new Frames; qApp->installNativeEventFilter(frames); }
    const auto h = reinterpret_cast<HWND>(w->winId());
    frames->all.insert(h, {w, w->contentItem()->findChild<QQuickItem *>(QStringLiteral("maximize")), false});
    constexpr UINT still = SWP_NOMOVE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE;
    SetWindowPos(h, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOSIZE | still);
    // While a window is made, Windows measures it with a title, and Qt keeps that smaller size for the contents. Two real changes of size tell it the right one.
    RECT r;
    GetWindowRect(h, &r);
    for (const int more : {1, 0}) SetWindowPos(h, nullptr, 0, 0, r.right - r.left, r.bottom - r.top + more, still);
    QTimer::singleShot(2000, w, [w, h] {
        RECT c;
        if (!GetClientRect(h, &c) || IsIconic(h)) return;
        const QSize real(c.right, c.bottom), known = (QSizeF(w->size()) * w->devicePixelRatio()).toSize();
        if (qAbs(real.width() - known.width()) > 2 || qAbs(real.height() - known.height()) > 2)
            qWarning("Amvon: the window “%s” is %d × %d, its contents %d × %d", qPrintable(w->title()), int(c.right), int(c.bottom), known.width(), known.height());
    });
}

void systemMenu(QQuickWindow *w)
{
    const auto h = reinterpret_cast<HWND>(w->winId());
    HMENU menu = GetSystemMenu(h, FALSE);
    if (!menu) return;
    const bool big = IsZoomed(h);
    const auto set = [&](UINT id, bool on) { EnableMenuItem(menu, id, MF_BYCOMMAND | (on ? MF_ENABLED : MF_GRAYED)); };
    set(SC_RESTORE, big); set(SC_MOVE, !big); set(SC_SIZE, !big); set(SC_MAXIMIZE, !big); set(SC_MINIMIZE, true);
    SetMenuDefaultItem(menu, SC_CLOSE, FALSE);
    POINT p;
    GetCursorPos(&p);
    if (const int chosen = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, h, nullptr)) PostMessageW(h, WM_SYSCOMMAND, WPARAM(chosen), 0);
}

} // namespace amvon::platform
