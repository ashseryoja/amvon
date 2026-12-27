#include "Geometry.h"
#include "SystemDisplays.h"
#include <QGuiApplication>
#include <QScreen>
#include <QWindow>
#include <algorithm>
#include <qt_windows.h>
#include <dwmapi.h>
#include <shobjidl.h>
#include <vector>

// Everything outputs ask of Windows itself.
namespace amvon::native {

namespace {
/// What Windows knows about the display behind a desktop area: `\\.\DISPLAY1` → its permanent path, its name, its rate.
struct Known { QString path, name; double rate = 0; bool isBuiltIn = false; };
QHash<QString, Known> known()
{
    QHash<QString, Known> all;
    std::vector<DISPLAYCONFIG_PATH_INFO> paths;
    std::vector<DISPLAYCONFIG_MODE_INFO> modes;
    // The number of displays may change between the two questions.
    for (int tries = 0; tries < 4; ++tries) {
        UINT32 p = 0, m = 0;
        if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &p, &m) != ERROR_SUCCESS) return all;
        paths.resize(p); modes.resize(m);
        const LONG r = QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &p, paths.data(), &m, modes.data(), nullptr);
        if (r == ERROR_INSUFFICIENT_BUFFER) continue;
        if (r != ERROR_SUCCESS) return all;
        paths.resize(p);
        break;
    }
    for (const auto &p : paths) {
        DISPLAYCONFIG_SOURCE_DEVICE_NAME source{};
        source.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME; source.header.size = sizeof source;
        source.header.adapterId = p.sourceInfo.adapterId; source.header.id = p.sourceInfo.id;
        if (DisplayConfigGetDeviceInfo(&source.header) != ERROR_SUCCESS) continue;
        const QString area = QString::fromWCharArray(source.viewGdiDeviceName);
        if (all.contains(area)) continue; // two displays with the same picture count as one
        DISPLAYCONFIG_TARGET_DEVICE_NAME target{};
        target.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME; target.header.size = sizeof target;
        target.header.adapterId = p.targetInfo.adapterId; target.header.id = p.targetInfo.id;
        Known k;
        if (DisplayConfigGetDeviceInfo(&target.header) == ERROR_SUCCESS) {
            k.path = QString::fromWCharArray(target.monitorDevicePath);
            k.name = QString::fromWCharArray(target.monitorFriendlyDeviceName).trimmed();
            const auto way = target.outputTechnology;
            k.isBuiltIn = way == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_INTERNAL || way == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_LVDS || way == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_DISPLAYPORT_EMBEDDED || way == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_UDI_EMBEDDED;
        }
        const auto &r = p.targetInfo.refreshRate;
        if (r.Denominator) k.rate = double(r.Numerator) / r.Denominator;
        all.insert(area, k);
    }
    return all;
}
/// The same number for the same display after every start.
quint32 number(const QString &s)
{
    quint32 h = 2166136261u;
    for (const QChar c : s) { h ^= c.unicode(); h *= 16777619u; }
    return h ? h : 1;
}
HWND handle(QWindow *w) { return reinterpret_cast<HWND>(w->winId()); }
template<class T> void set(HWND h, DWORD what, const T &value) { DwmSetWindowAttribute(h, what, &value, sizeof value); }

/// Windows that cover a display. When something else comes to the front, the taskbar may come up with it; they go above it again.
std::vector<HWND> covering;
HWINEVENTHOOK hook = nullptr;
void raiseAll()
{
    for (HWND h : covering)
        if (IsWindowVisible(h)) SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOSENDCHANGING);
}
void CALLBACK otherInFront(HWINEVENTHOOK, DWORD, HWND h, LONG, LONG, DWORD, DWORD) { if (std::find(covering.begin(), covering.end(), h) == covering.end()) raiseAll(); }
ITaskbarList2 *taskbar()
{
    static ITaskbarList2 *t = [] {
        ITaskbarList2 *bar = nullptr;
        if (FAILED(CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&bar)))) return static_cast<ITaskbarList2 *>(nullptr);
        if (FAILED(bar->HrInit())) { bar->Release(); bar = nullptr; }
        return bar;
    }();
    return t;
}
}

QList<Monitor> monitors()
{
    QList<Monitor> l;
    const auto all = known();
    for (auto *s : QGuiApplication::screens()) {
        const auto *n = s->nativeInterface<QNativeInterface::QWindowsScreen>();
        MONITORINFOEXW m{};
        m.cbSize = sizeof m;
        if (!n || !GetMonitorInfoW(n->handle(), &m)) continue; // already gone
        const QString area = QString::fromWCharArray(m.szDevice);
        const Known k = all.value(area);
        const QString name = k.name.isEmpty() ? k.isBuiltIn ? QStringLiteral("Built-in display") : QStringLiteral("Display") : k.name;
        const QRect r(m.rcMonitor.left, m.rcMonitor.top, m.rcMonitor.right - m.rcMonitor.left, m.rcMonitor.bottom - m.rcMonitor.top);
        const QString path = k.path.isEmpty() ? area : k.path;
        l.append({s, {number(path), k.path.isEmpty() ? std::nullopt : std::optional(k.path), name, QRectF(s->geometry()), QSizeF(r.size()), k.rate > 0 ? k.rate : s->refreshRate(), (m.dwFlags & MONITORINFOF_PRIMARY) != 0}, r});
    }
    std::stable_sort(l.begin(), l.end(), [](const Monitor &a, const Monitor &b) { return a.info.isMain && !b.info.isMain; });
    return l;
}
void keepAwake(bool on) { SetThreadExecutionState(on ? ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED : ES_CONTINUOUS); }

// Numbers of DwmSetWindowAttribute; the newer ones are not in the headers of older kits, and older systems refuse them without harm.
constexpr DWORD noTransitions = 3, notInPeek = 12, cloaked = 13, dark = 20, corners = 33, borderColor = 34;

void dress(QWindow *w, bool covers)
{
    const HWND h = handle(w);
    if (!covers) { set(h, dark, BOOL(TRUE)); return; }
    set(h, noTransitions, BOOL(TRUE));
    set(h, notInPeek, BOOL(TRUE));
    set(h, corners, DWORD(1));                // square
    set(h, borderColor, COLORREF(0xFFFFFFFE)); // none
    // Shown, but not to be seen before its first picture is there.
    set(h, cloaked, BOOL(TRUE));
    if (std::find(covering.begin(), covering.end(), h) == covering.end()) covering.push_back(h);
    if (!hook) hook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, otherInFront, 0, 0, WINEVENT_OUTOFCONTEXT);
}
void place(QWindow *w, const QRect &r)
{
    const HWND h = handle(w);
    SetWindowPos(h, HWND_TOPMOST, r.x(), r.y(), r.width(), r.height(), SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    // The taskbar of this display stays below, as it does under a film in full screen.
    if (auto *t = taskbar()) t->MarkFullscreenWindow(h, TRUE);
}
void reveal(QWindow *w) { if (w->handle()) set(handle(w), cloaked, BOOL(FALSE)); }
void takeKeys(QWindow *w)
{
    w->requestActivate();
    SetForegroundWindow(handle(w));
}
bool message(QWindow *w, void *raw, qintptr *result, const std::optional<QRect> &to, double aspect)
{
    const MSG &m = *static_cast<MSG *>(raw);
    switch (m.message) {
    case WM_WINDOWPOSCHANGING: {
        // Nobody moves it: not Windows, when a display goes or changes its scaling, and not Qt, which counts in units that are not always whole pixels.
        if (!to) return false;
        auto &p = *reinterpret_cast<WINDOWPOS *>(m.lParam);
        if (!(p.flags & SWP_NOMOVE)) { p.x = to->x(); p.y = to->y(); }
        if (!(p.flags & SWP_NOSIZE)) { p.cx = to->width(); p.cy = to->height(); }
        return false;
    }
    case WM_SIZING: {
        if (to || aspect <= 0) return false;
        auto &r = *reinterpret_cast<RECT *>(m.lParam);
        RECT whole, inside;
        GetWindowRect(m.hwnd, &whole);
        GetClientRect(m.hwnd, &inside);
        POINT corner{0, 0};
        ClientToScreen(m.hwnd, &corner);
        const QMargins frame(corner.x - whole.left, corner.y - whole.top, whole.right - corner.x - inside.right, whole.bottom - corner.y - inside.bottom);
        const auto edge = m.wParam;
        const double k = w->devicePixelRatio();
        const QRect now(r.left, r.top, r.right - r.left, r.bottom - r.top);
        const QRect s = geometry::shaped(now, frame, aspect, edge != WMSZ_TOP && edge != WMSZ_BOTTOM, edge == WMSZ_LEFT || edge == WMSZ_TOPLEFT || edge == WMSZ_BOTTOMLEFT, edge == WMSZ_TOP || edge == WMSZ_TOPLEFT || edge == WMSZ_TOPRIGHT, QSize(qRound(160 * k), qRound(90 * k)));
        r = RECT{s.x(), s.y(), s.x() + s.width(), s.y() + s.height()};
        *result = TRUE;
        return true;
    }
    case WM_NCDESTROY:
        covering.erase(std::remove(covering.begin(), covering.end(), m.hwnd), covering.end());
        if (covering.empty() && hook) { UnhookWinEvent(hook); hook = nullptr; }
        return false;
    default: return false;
    }
}

} // namespace amvon::native
