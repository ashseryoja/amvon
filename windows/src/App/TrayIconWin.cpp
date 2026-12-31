#include "TrayIcon.h"
#include <QGuiApplication>
#include <QScreen>
#include <windows.h>
#include <shellapi.h>

namespace amvon::platform {

class WindowsTrayIcon : public TrayIcon {
    static constexpr UINT message = WM_APP + 1, number = 1;
public:
    explicit WindowsTrayIcon(const QString &name) : name(name), taskbarMade(RegisterWindowMessageW(L"TaskbarCreated"))
    {
        WNDCLASSEXW c{};
        c.cbSize = sizeof c; c.lpfnWndProc = hear; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = L"AmvonTray";
        RegisterClassExW(&c);
        // A window nobody sees. One for messages only would not hear that the taskbar started anew.
        window = CreateWindowExW(WS_EX_TOOLWINDOW, c.lpszClassName, L"Amvon", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, c.hInstance, nullptr);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
        ChangeWindowMessageFilterEx(window, taskbarMade, MSGFLT_ALLOW, nullptr);
    }
    ~WindowsTrayIcon() override
    {
        auto d = data(0);
        Shell_NotifyIconW(NIM_DELETE, &d);
        DestroyWindow(window);
        if (icon) DestroyIcon(icon);
    }
    void renew() override
    {
        if (!picture) return;
        HWND bar = FindWindowW(L"Shell_TrayWnd", nullptr);
        HICON next = picture(GetSystemMetricsForDpi(SM_CXSMICON, bar ? GetDpiForWindow(bar) : GetDpiForSystem())).toHICON(), old = icon;
        icon = next;
        auto d = data(NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP);
        if (!Shell_NotifyIconW(NIM_MODIFY, &d) && Shell_NotifyIconW(NIM_ADD, &d)) { d.uVersion = NOTIFYICON_VERSION_4; Shell_NotifyIconW(NIM_SETVERSION, &d); }
        if (old) DestroyIcon(old);
    }
    QRect place() const override
    {
        NOTIFYICONIDENTIFIER i{};
        i.cbSize = sizeof i; i.hWnd = window; i.uID = number;
        RECT r;
        if (FAILED(Shell_NotifyIconGetRect(&i, &r))) return {};
        const QPoint middle((r.left + r.right) / 2, (r.top + r.bottom) / 2);
        for (const auto *s : QGuiApplication::screens()) {
            // The upper left corner of a screen is the same in points and in pixels.
            const QRect g = s->geometry();
            const qreal scale = s->devicePixelRatio();
            if (!QRect(g.topLeft(), (QSizeF(g.size()) * scale).toSize()).contains(middle)) continue;
            const auto at = [&](LONG x, LONG y) { return g.topLeft() + QPoint(qRound((x - g.x()) / scale), qRound((y - g.y()) / scale)); };
            return QRect(at(r.left, r.top), at(r.right, r.bottom));
        }
        return {};
    }
private:
    NOTIFYICONDATAW data(UINT flags) const
    {
        NOTIFYICONDATAW d{};
        d.cbSize = sizeof d; d.hWnd = window; d.uID = number; d.uFlags = flags; d.uCallbackMessage = message; d.hIcon = icon;
        name.left(int(std::size(d.szTip)) - 1).toWCharArray(d.szTip);
        return d;
    }
    void click()
    {
        // The Enter key is reported twice.
        const ULONGLONG now = GetTickCount64();
        if (now - lastClick < 150) return;
        lastClick = now;
        if (clicked) clicked();
    }
    void openMenu(POINT p)
    {
        HMENU m = CreatePopupMenu();
        for (int i = 0; i < menu.size(); ++i) AppendMenuW(m, MF_STRING, UINT_PTR(i + 1), reinterpret_cast<const wchar_t *>(menu[i].title.utf16()));
        SetMenuDefaultItem(m, 0, TRUE);
        // Without these two a click beside the menu would not close it.
        SetForegroundWindow(window);
        const int chosen = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, p.x, p.y, 0, window, nullptr);
        PostMessageW(window, WM_NULL, 0, 0);
        DestroyMenu(m);
        if (chosen > 0 && chosen <= menu.size()) { const auto run = menu[chosen - 1].action; run(); }
    }
    static LRESULT CALLBACK hear(HWND h, UINT m, WPARAM w, LPARAM l)
    {
        auto *me = reinterpret_cast<WindowsTrayIcon *>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (!me) return DefWindowProcW(h, m, w, l);
        if (m == me->taskbarMade || m == WM_DPICHANGED || (m == WM_DISPLAYCHANGE)) { me->renew(); return 0; }
        if (m == message) {
            const UINT what = LOWORD(l);
            if (what == NIN_SELECT || what == NIN_KEYSELECT) me->click();
            else if (what == WM_CONTEXTMENU) me->openMenu({GET_X(w), GET_Y(w)});
            return 0;
        }
        return DefWindowProcW(h, m, w, l);
    }
    static LONG GET_X(WPARAM w) { return static_cast<short>(LOWORD(w)); }
    static LONG GET_Y(WPARAM w) { return static_cast<short>(HIWORD(w)); }
    QString name;
    UINT taskbarMade;
    HWND window = nullptr;
    HICON icon = nullptr;
    ULONGLONG lastClick = 0;
};
std::unique_ptr<TrayIcon> makeTrayIcon(const QString &name) { return std::make_unique<WindowsTrayIcon>(name); }

} // namespace amvon::platform
