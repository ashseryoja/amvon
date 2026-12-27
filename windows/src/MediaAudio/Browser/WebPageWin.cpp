// The browser on Windows: WebView2, the engine of Microsoft Edge, which is part of Windows 11 and of most computers with Windows 10.
// The page lies in no window. It draws into a visual of Windows, and Windows hands over a picture of that visual whenever something in it changes:
// no yellow border, nothing of the desktop in the picture, and the full size whatever the window of the operator is like.
#include "WebPage.h"
#include <QCoreApplication>
#include <QDir>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QPointer>
#include <QTimer>
#include <QVideoFrame>
#include <QVideoFrameFormat>
#include <QWindow>
#include <cstring>
#include <mutex>
#include <utility>
#include <vector>
#include "WebView2Win.h"
#include <d3d11.h>
#include <d3d11_4.h>
#include <dispatcherqueue.h>
#include <dxgi1_2.h>
#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Numerics.h>
#include <winrt/Windows.Graphics.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Composition.h>
#include <windows.graphics.directx.direct3d11.interop.h>

namespace amvon {

namespace {
namespace cap = winrt::Windows::Graphics::Capture;
namespace comp = winrt::Windows::UI::Composition;
using winrt::com_ptr;

QString taken(LPWSTR s) { const QString r = s ? QString::fromWCharArray(s) : QString(); if (s) CoTaskMemFree(s); return r; }
/// Words the engine gives: `words(args, &edge::DialogArgs::get_Message)`.
template<class I, class B> QString words(I *i, HRESULT (STDMETHODCALLTYPE B::*get)(LPWSTR *)) { LPWSTR s = nullptr; return i && SUCCEEDED((i->*get)(&s)) ? taken(s) : QString(); }
template<class T, class I, class B> T value(I *i, HRESULT (STDMETHODCALLTYPE B::*get)(T *), T otherwise = {}) { T v = otherwise; return i && SUCCEEDED((i->*get)(&v)) ? v : otherwise; }
std::wstring wide(const QString &s) { return s.toStdWString(); }

/// Pictures of a visual, one whenever it has changed.
class Film {
public:
    using Out = std::function<void(const QVideoFrame &)>;
    /// `lost`: the graphics chip was reset or its driver replaced. Everything here has to be made again.
    Film(Out out, std::function<void()> lost)
    {
        state->out = std::move(out); state->lost = std::move(lost);
        const UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
        com_ptr<ID3D11Device> d;
        HRESULT r = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, nullptr, 0, D3D11_SDK_VERSION, d.put(), nullptr, state->context.put());
        if (FAILED(r)) { d = nullptr; state->context = nullptr; r = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags, nullptr, 0, D3D11_SDK_VERSION, d.put(), nullptr, state->context.put()); }
        winrt::check_hresult(r);
        // Windows draws into the pictures from threads of its own.
        auto m = d.try_as<ID3D11Multithread>();
        if (!m) m = state->context.try_as<ID3D11Multithread>();
        if (m) m->SetMultithreadProtected(TRUE);
        com_ptr<::IInspectable> i;
        winrt::check_hresult(CreateDirect3D11DeviceFromDXGIDevice(d.as<IDXGIDevice>().get(), i.put()));
        device = i.as<winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice>();
        state->device = d;
    }
    ~Film() { stop(); }
    /// A new start always brings a picture, even of a page that lies still.
    void start(const comp::Visual &v, const QSize &size)
    {
        stop();
        const auto format = winrt::Windows::Graphics::DirectX::DirectXPixelFormat::B8G8R8A8UIntNormalized;
        const winrt::Windows::Graphics::SizeInt32 s{size.width(), size.height()};
        const auto item = cap::GraphicsCaptureItem::CreateFromVisual(v);
        // Before version 1903 of Windows 10 the pictures come through the thread that asked for them.
        try { pool = cap::Direct3D11CaptureFramePool::CreateFreeThreaded(device, format, 2, s); }
        catch (const winrt::hresult_error &) { pool = cap::Direct3D11CaptureFramePool::Create(device, format, 2, s); }
        run = std::make_shared<Run>();
        arrived = pool.FrameArrived([st = state, r = run](const cap::Direct3D11CaptureFramePool &p, const winrt::Windows::Foundation::IInspectable &) { take(*st, *r, p); });
        session = pool.CreateCaptureSession(item);
        if (const auto x = session.try_as<cap::IGraphicsCaptureSession2>()) x.IsCursorCaptureEnabled(false);
        session.StartCapture();
    }
    void stop()
    {
        if (run) { const std::lock_guard l(run->m); run->isOver = true; }
        run.reset();
        try {
            if (pool) pool.FrameArrived(arrived);
            if (session) session.Close();
            if (pool) pool.Close();
        } catch (const winrt::hresult_error &) {} // the graphics chip is gone, and they with it
        session = nullptr; pool = nullptr;
    }
private:
    struct Run { std::mutex m; bool isOver = false; };
    struct State { std::mutex m; Out out; std::function<void()> lost; com_ptr<ID3D11Device> device; com_ptr<ID3D11DeviceContext> context; com_ptr<ID3D11Texture2D> copy; QSize size; };
    static void take(State &s, Run &r, const cap::Direct3D11CaptureFramePool &from)
    {
        const std::lock_guard run(r.m);
        if (r.isOver) return;
        try {
            auto frame = from.TryGetNextFrame();
            if (!frame) return;
            // Only the newest counts.
            while (const auto next = from.TryGetNextFrame()) { frame.Close(); frame = next; }
            com_ptr<ID3D11Texture2D> t;
            winrt::check_hresult(frame.Surface().as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>()->GetInterface(__uuidof(ID3D11Texture2D), t.put_void()));
            const std::lock_guard l(s.m);
            D3D11_TEXTURE2D_DESC d{};
            t->GetDesc(&d);
            const QSize size(int(d.Width), int(d.Height));
            if (!s.copy || s.size != size) {
                d.MipLevels = d.ArraySize = 1; d.SampleDesc.Count = 1; d.SampleDesc.Quality = 0;
                d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; d.MiscFlags = 0;
                s.copy = nullptr;
                winrt::check_hresult(s.device->CreateTexture2D(&d, nullptr, s.copy.put()));
                s.size = size;
            }
            s.context->CopyResource(s.copy.get(), t.get());
            frame.Close();
            D3D11_MAPPED_SUBRESOURCE m{};
            winrt::check_hresult(s.context->Map(s.copy.get(), 0, D3D11_MAP_READ, 0, &m));
            QVideoFrame f(QVideoFrameFormat(size, QVideoFrameFormat::Format_BGRX8888));
            const bool ok = f.map(QVideoFrame::WriteOnly);
            if (ok) {
                const qsizetype wanted = qsizetype(size.width()) * 4;
                for (int y = 0; y < size.height(); ++y) std::memcpy(f.bits(0) + qsizetype(y) * f.bytesPerLine(0), static_cast<const uchar *>(m.pData) + qsizetype(y) * qsizetype(m.RowPitch), size_t(wanted));
                f.unmap();
            }
            s.context->Unmap(s.copy.get(), 0);
            if (ok) s.out(f);
        } catch (const winrt::hresult_error &) {
            if (FAILED(s.device->GetDeviceRemovedReason())) { r.isOver = true; s.lost(); }
        }
    }
    const std::shared_ptr<State> state = std::make_shared<State>();
    std::shared_ptr<Run> run;
    winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice device{nullptr};
    cap::Direct3D11CaptureFramePool pool{nullptr};
    cap::GraphicsCaptureSession session{nullptr};
    winrt::event_token arrived;
};

QString why(int status)
{
    switch (status) {
    case 1: case 2: case 3: case 4: case 5: return QStringLiteral("The site cannot prove who it is: its certificate is not valid.");
    case 6: return QStringLiteral("The server cannot be reached.");
    case 7: return QStringLiteral("The server takes too long to answer.");
    case 8: return QStringLiteral("The answer of the server cannot be read.");
    case 9: case 10: return QStringLiteral("The connection was interrupted.");
    case 11: return QStringLiteral("There is no connection to the internet.");
    case 12: return QStringLiteral("Could not connect to the server.");
    case 13: return QStringLiteral("A server with this name was not found.");
    case 15: return QStringLiteral("The site leads in circles.");
    case 17: case 18: return QStringLiteral("The server wants a name and a password.");
    default: return QStringLiteral("Something went wrong on the way.");
    }
}
Qt::CursorShape shape(UINT32 id)
{
    switch (id) {
    case 32513: return Qt::IBeamCursor;
    case 32514: return Qt::WaitCursor;
    case 32515: return Qt::CrossCursor;
    case 32516: return Qt::UpArrowCursor;
    case 32642: return Qt::SizeFDiagCursor;
    case 32643: return Qt::SizeBDiagCursor;
    case 32644: return Qt::SizeHorCursor;
    case 32645: return Qt::SizeVerCursor;
    case 32646: return Qt::SizeAllCursor;
    case 32648: return Qt::ForbiddenCursor;
    case 32649: return Qt::PointingHandCursor;
    case 32650: return Qt::BusyCursor;
    case 32651: return Qt::WhatsThisCursor;
    default: return Qt::ArrowCursor;
    }
}
} // namespace

class WinPage final : public WebPage {
public:
    WinPage(const Options &o, std::wstring file) : options(o), library(std::move(file))
    {
        // Whoever made this page listens to it a moment later.
        QTimer::singleShot(0, this, [this] { begin(3); });
    }
    ~WinPage() override
    {
        alive->isOver = true;
        film.reset();
        if (controller) {
            // The engine must not lose its page while it is telling something about it.
            if (alive->depth > 0) QMetaObject::invokeMethod(qApp, [c = controller] { c->Close(); }, Qt::QueuedConnection);
            else controller->Close();
        }
        view = nullptr; composition = nullptr; controller3 = nullptr; controller = nullptr; environment = nullptr;
        inner = nullptr; outer = nullptr; compositor = nullptr;
        if (helper) DestroyWindow(helper);
    }

    // MARK: What it is told

    void load(const QUrl &u) override { then([this, u] { offered = false; if (FAILED(view->Navigate(wide(QString::fromUtf8(u.toEncoded())).c_str()))) emit failed(u, why(0)); }); }
    void back() override { then([this] { view->GoBack(); }); }
    void forward() override { then([this] { view->GoForward(); }); }
    void reload() override { then([this] { view->Reload(); }); }
    void stop() override { if (view) view->Stop(); }
    void run(const QString &s) override { then([this, s] { view->ExecuteScript(wide(s).c_str(), nullptr); }); }
    void zoom(double f) override { if (std::exchange(factor, f) != f && controller) controller->put_ZoomFactor(f); }
    void setMuted(bool on) override { isMuted = on; applySound(); }
    void resize(const QSize &p, double k) override
    {
        if (p.isEmpty()) return;
        size = p; ratio = k;
        applySize();
        shoot();
    }
    void setAwake(bool on) override
    {
        if (std::exchange(isAwake, on) == on || !controller) return;
        controller->put_IsVisible(on);
        shoot();
    }
    void place(QWindow *w, const QPoint &at) override
    {
        if (w != window) {
            if (window) window->removeEventFilter(this);
            window = w;
            if (w) w->installEventFilter(this);
        }
        corner = at;
        applyPlace();
    }
    void forget(std::function<void()> done) override
    {
        then([this, done = std::move(done)] {
            com_ptr<edge::Profile> p;
            if (const auto v = view.try_as<edge::View13>()) v->get_Profile(p.put());
            const auto p2 = p ? p.try_as<edge::Profile2>() : nullptr;
            if (p2) p2->ClearBrowsingDataAll(answer<HRESULT>(edge::dataCleared, [done](HRESULT r) { if (SUCCEEDED(r)) done(); }).get());
        });
    }

    // MARK: Mouse and keys

    void mouse(QEvent::Type t, const QPointF &at, Qt::MouseButton b, Qt::MouseButtons all, Qt::KeyboardModifiers m) override
    {
        int kind = WM_MOUSEMOVE;
        UINT32 data = 0;
        const auto of = [&](int down, int up, int twice) { return t == QEvent::MouseButtonPress ? down : t == QEvent::MouseButtonDblClick ? twice : up; };
        if (t != QEvent::MouseMove) switch (b) {
        case Qt::LeftButton: kind = of(WM_LBUTTONDOWN, WM_LBUTTONUP, WM_LBUTTONDBLCLK); break;
        case Qt::RightButton: kind = of(WM_RBUTTONDOWN, WM_RBUTTONUP, WM_RBUTTONDBLCLK); break;
        case Qt::MiddleButton: kind = of(WM_MBUTTONDOWN, WM_MBUTTONUP, WM_MBUTTONDBLCLK); break;
        case Qt::BackButton: data = XBUTTON1; kind = of(WM_XBUTTONDOWN, WM_XBUTTONUP, WM_XBUTTONDBLCLK); break;
        case Qt::ForwardButton: data = XBUTTON2; kind = of(WM_XBUTTONDOWN, WM_XBUTTONUP, WM_XBUTTONDBLCLK); break;
        default: return;
        }
        send(kind, data, at, all, m);
    }
    void wheel(const QPointF &at, const QPoint &d, Qt::MouseButtons all, Qt::KeyboardModifiers m) override
    {
        if (d.y()) send(WM_MOUSEWHEEL, static_cast<UINT32>(d.y()), at, all, m);
        if (d.x()) send(WM_MOUSEHWHEEL, static_cast<UINT32>(-d.x()), at, all, m); // Windows counts to the right, Qt to the left
    }
    void leave() override { if (composition) composition->SendMouseInput(WM_MOUSELEAVE, 0, 0, POINT{0, 0}); }
    void focus(bool on) override
    {
        if (!controller) return;
        if (on) { controller->MoveFocus(0); return; }
        // Only out of the page, never away from another window or program.
        const HWND w = parent;
        if (w && w != helper && GetFocus() != w && GetForegroundWindow() == GetAncestor(w, GA_ROOT)) SetFocus(w);
    }
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (o == window && controller && (e->type() == QEvent::Move || e->type() == QEvent::Resize || e->type() == QEvent::WindowStateChange)) controller->NotifyParentWindowPositionChanged();
        return WebPage::eventFilter(o, e);
    }

private:
    /// Whether the page still exists, and how many calls of the engine are going on.
    struct Alive { bool isOver = false; int depth = 0; };
    template<class... A, class F> com_ptr<IUnknown> answer(const GUID &kind, F f)
    {
        com_ptr<IUnknown> r;
        r.attach(new edge::Call<A...>(kind, [a = alive, f = std::move(f)](A... x) { if (a->isOver) return; ++a->depth; f(x...); --a->depth; }));
        return r;
    }
    void then(std::function<void()> f) { if (isReady) f(); else waiting.push_back(std::move(f)); }
    void send(int kind, UINT32 data, const QPointF &at, Qt::MouseButtons all, Qt::KeyboardModifiers m)
    {
        if (!composition) return;
        const int keys = (all & Qt::LeftButton ? MK_LBUTTON : 0) | (all & Qt::RightButton ? MK_RBUTTON : 0) | (all & Qt::MiddleButton ? MK_MBUTTON : 0) | (all & Qt::BackButton ? MK_XBUTTON1 : 0) | (all & Qt::ForwardButton ? MK_XBUTTON2 : 0)
            | (m & Qt::ShiftModifier ? MK_SHIFT : 0) | (m & Qt::ControlModifier ? MK_CONTROL : 0);
        const QPoint p = at.toPoint();
        composition->SendMouseInput(kind, keys, data, POINT{p.x(), p.y()});
    }

    // MARK: Start

    /// The engine of a page that was closed just now may still be going down: then it is asked again.
    void begin(int tries)
    {
        try {
            static const HRESULT c = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            if (c == RPC_E_CHANGED_MODE) return give(QStringLiteral("The browser cannot start in this part of the program."));
            queue();
            if (!compositor) {
                compositor = comp::Compositor();
                outer = compositor.CreateContainerVisual();
                inner = compositor.CreateContainerVisual();
                inner.RelativeSizeAdjustment({1, 1});
                outer.Children().InsertAtTop(inner);
                outer.IsVisible(true);
            }
            if (!cap::GraphicsCaptureSession::IsSupported()) return give(QStringLiteral("This Windows does not hand over pictures of a page. Version 1809 or later is needed."));
        } catch (const winrt::hresult_error &e) { return give(problem(e.code())); }
        if (!helper) {
            static const wchar_t *name = L"AmvonBrowser";
            static const bool isKnown = [] { WNDCLASSW k{}; k.lpfnWndProc = DefWindowProcW; k.hInstance = GetModuleHandleW(nullptr); k.lpszClassName = name; return RegisterClassW(&k) != 0; }();
            if (isKnown) helper = CreateWindowExW(0, name, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
            parent = helper;
            if (!helper) return give(problem(HRESULT_FROM_WIN32(GetLastError())));
        }
        // Videos start by themselves when they are to be shown, and a window in front of ours does not stop them.
        std::wstring arguments = L"--autoplay-policy=no-user-gesture-required --disable-features=CalculateNativeWinOcclusion,msWebOOUI";
        if (options.isSilent) arguments += L" --mute-audio";
        const auto again = [this, tries](HRESULT r) { if (tries > 1) QTimer::singleShot(600, this, [this, tries] { begin(tries - 1); }); else give(problem(r)); };
        const HRESULT r = edge::start(library, wide(QDir::toNativeSeparators(options.folder)), arguments, answer<HRESULT, edge::Environment *>(edge::environmentReady, [this, again](HRESULT e, edge::Environment *v) {
            if (FAILED(e) || !v) return again(e);
            com_ptr<edge::Environment3> v3;
            if (FAILED(v->QueryInterface(__uuidof(edge::Environment3), v3.put_void()))) return give(QStringLiteral("The WebView2 Runtime of this computer is too old. Update it, then try again."));
            environment = v3;
            const HRESULT m = v3->CreateCoreWebView2CompositionController(helper, answer<HRESULT, edge::Composition *>(edge::controllerReady, [this, again](HRESULT x, edge::Composition *p) { if (FAILED(x) || !p) again(x); else furnish(p); }).get());
            if (FAILED(m)) again(m);
        }).get());
        if (FAILED(r)) again(r);
    }
    /// Visuals need a queue of Windows in their thread. It stays as long as the program.
    static void queue()
    {
        if (winrt::Windows::System::DispatcherQueue::GetForCurrentThread()) return;
        winrt::Windows::System::DispatcherQueueController kept{nullptr};
        const DispatcherQueueOptions o{sizeof(DispatcherQueueOptions), DQTYPE_THREAD_CURRENT, DQTAT_COM_NONE};
        winrt::check_hresult(CreateDispatcherQueueController(o, reinterpret_cast<PDISPATCHERQUEUECONTROLLER *>(winrt::put_abi(kept))));
        winrt::detach_abi(kept);
    }
    static QString problem(HRESULT r) { return QStringLiteral("The browser could not start (error 0x%1).").arg(quint32(r), 8, 16, QLatin1Char('0')); }
    void give(const QString &words) { QMetaObject::invokeMethod(this, [this, words] { emit broke(words); }, Qt::QueuedConnection); }

    void furnish(edge::Composition *p)
    {
        composition.copy_from(p);
        controller = composition.try_as<edge::Controller>();
        if (!controller || FAILED(controller->get_CoreWebView2(view.put())) || !view) return give(problem(E_NOINTERFACE));
        controller3 = controller.try_as<edge::Controller3>();
        composition->put_RootVisualTarget(static_cast<::IUnknown *>(winrt::get_unknown(inner)));
        com_ptr<edge::Settings> s;
        view->get_Settings(s.put());
        if (s) {
            s->put_IsWebMessageEnabled(TRUE); s->put_AreDefaultScriptDialogsEnabled(FALSE); s->put_IsStatusBarEnabled(FALSE); s->put_AreDevToolsEnabled(FALSE);
            s->put_AreHostObjectsAllowed(FALSE); s->put_IsZoomControlEnabled(FALSE); s->put_IsBuiltInErrorPageEnabled(FALSE);
            if (const auto s3 = s.try_as<edge::Settings3>()) s3->put_AreBrowserAcceleratorKeysEnabled(FALSE);
        }
        if (controller3) { controller3->put_ShouldDetectMonitorScaleChanges(FALSE); controller3->put_BoundsMode(0); }
        listen();
        applySize(); applyPlace(); applySound();
        if (factor != 1) controller->put_ZoomFactor(factor);
        controller->put_IsVisible(isAwake);
        shoot();
        const auto ready = [this] {
            isReady = true;
            for (const auto &f : std::exchange(waiting, {})) f();
        };
        const HRESULT r = view->AddScriptToExecuteOnDocumentCreated(wide(options.script).c_str(), answer<HRESULT, LPCWSTR>(edge::scriptAdded, [ready](HRESULT, LPCWSTR) { ready(); }).get());
        if (FAILED(r)) ready();
    }
    void listen()
    {
        using edge::View;
        edge::Token t = 0;
        const auto offer = [this] { offered = true; emit addressChanged(QUrl(words(view.get(), &View::get_Source))); emit fileOffered(); };
        view->add_NavigationStarting(answer<View *, edge::StartingArgs *>(edge::starting, [this](View *, edge::StartingArgs *a) {
            const QUrl u(words(a, &edge::StartingArgs::get_Uri));
            if (!mayOpen(u, options.allowsFiles)) { a->put_Cancel(TRUE); return; }
            target = u; offered = false; isErrorPage = false;
            emit loadingChanged(true);
            emit progressChanged(0.1);
            emit addressChanged(u);
        }).get(), &t);
        view->add_FrameNavigationStarting(answer<View *, edge::StartingArgs *>(edge::starting, [this](View *, edge::StartingArgs *a) { if (!mayOpen(QUrl(words(a, &edge::StartingArgs::get_Uri)), options.allowsFiles)) a->put_Cancel(TRUE); }).get(), &t);
        view->add_SourceChanged(answer<View *, IUnknown *>(edge::sourceChanged, [this](View *v, IUnknown *) { emit addressChanged(QUrl(words(v, &View::get_Source))); }).get(), &t);
        view->add_ContentLoading(answer<View *, edge::ContentArgs *>(edge::contentLoading, [this](View *v, edge::ContentArgs *a) {
            isErrorPage = value(a, &edge::ContentArgs::get_IsErrorPage) != FALSE;
            emit progressChanged(0.5);
            if (!isErrorPage) emit begun(QUrl(words(v, &View::get_Source)));
        }).get(), &t);
        view->add_HistoryChanged(answer<View *, IUnknown *>(edge::historyMoved, [this](View *v, IUnknown *) { emit historyChanged(value(v, &View::get_CanGoBack) != FALSE, value(v, &View::get_CanGoForward) != FALSE); }).get(), &t);
        view->add_NavigationCompleted(answer<View *, edge::CompletedArgs *>(edge::completed, [this](View *, edge::CompletedArgs *a) {
            const bool ok = value(a, &edge::CompletedArgs::get_IsSuccess) != FALSE;
            const int status = value(a, &edge::CompletedArgs::get_WebErrorStatus);
            emit progressChanged(1);
            emit loadingChanged(false);
            // Stopped by hand, a file that is not fetched, or a page of the server that says what is wrong: none of these is a failure.
            if (ok || status == 14 || std::exchange(offered, false) || (status == 0 && !isErrorPage)) return;
            emit failed(target, why(status));
        }).get(), &t);
        view->add_DocumentTitleChanged(answer<View *, IUnknown *>(edge::titleMoved, [this](View *v, IUnknown *) { emit titleChanged(words(v, &View::get_DocumentTitle)); }).get(), &t);
        view->add_WebMessageReceived(answer<View *, edge::MessageArgs *>(edge::messageReceived, [this](View *, edge::MessageArgs *a) {
            const auto o = QJsonDocument::fromJson(words(a, &edge::MessageArgs::get_WebMessageAsJson).toUtf8()).object();
            if (!o.isEmpty()) emit told(o);
        }).get(), &t);
        // What wants a window of its own opens here.
        view->add_NewWindowRequested(answer<View *, edge::NewWindowArgs *>(edge::newWindow, [this](View *, edge::NewWindowArgs *a) {
            a->put_Handled(TRUE);
            const QUrl u(words(a, &edge::NewWindowArgs::get_Uri));
            if (mayOpen(u, options.allowsFiles) && u.scheme() != u"about") QMetaObject::invokeMethod(this, [this, u] { load(u); }, Qt::QueuedConnection);
        }).get(), &t);
        view->add_ScriptDialogOpening(answer<View *, edge::DialogArgs *>(edge::dialogOpening, [this](View *, edge::DialogArgs *a) {
            const int kind = value(a, &edge::DialogArgs::get_Kind);
            if (kind == 3) { a->Accept(); return; } // "Do you want to leave this page?": yes
            Question q;
            q.kind = kind == 1 ? Question::Kind::Confirm : kind == 2 ? Question::Kind::Type : Question::Kind::Tell;
            q.site = QUrl(words(a, &edge::DialogArgs::get_Uri)).host(); q.words = words(a, &edge::DialogArgs::get_Message); q.preset = words(a, &edge::DialogArgs::get_DefaultText);
            com_ptr<edge::Deferral> d;
            com_ptr<edge::DialogArgs> args;
            args.copy_from(a);
            if (FAILED(a->GetDeferral(d.put())) || !d) return;
            q.answer = [args, d, kind](bool ok, const QString &typed) {
                if (ok && kind == 2) args->put_ResultText(wide(typed).c_str());
                if (ok) args->Accept();
                d->Complete();
            };
            emit asked(q);
        }).get(), &t);
        view->add_ProcessFailed(answer<View *, edge::FailedArgs *>(edge::processFailed, [this](View *, edge::FailedArgs *a) {
            // Helpers of the engine come back by themselves, and a page that thinks for a while may find its way again.
            const int kind = value(a, &edge::FailedArgs::get_ProcessFailedKind, 4);
            if (kind == 0 || kind == 1) emit crashed(kind == 0);
        }).get(), &t);
        if (const auto v4 = view.try_as<edge::View4>()) v4->add_DownloadStarting(answer<View *, edge::DownloadArgs *>(edge::downloadStarting, [offer](View *, edge::DownloadArgs *a) { a->put_Cancel(TRUE); a->put_Handled(TRUE); offer(); }).get(), &t);
        composition->add_CursorChanged(answer<edge::Composition *, IUnknown *>(edge::cursorMoved, [this](edge::Composition *c, IUnknown *) { emit cursorChanged(QCursor(shape(value(c, &edge::Composition::get_SystemCursorId)))); }).get(), &t);
        controller->add_GotFocus(answer<edge::Controller *, IUnknown *>(edge::focusChanged, [this](edge::Controller *, IUnknown *) { emit focused(); }).get(), &t);
        controller->add_AcceleratorKeyPressed(answer<edge::Controller *, edge::KeyArgs *>(edge::keyPressed, [this](edge::Controller *, edge::KeyArgs *a) { if (key(a)) a->put_Handled(TRUE); }).get(), &t);
    }
    bool key(edge::KeyArgs *a)
    {
        const int kind = value(a, &edge::KeyArgs::get_KeyEventKind, 1);
        if ((kind != 0 && kind != 2) || !onKey) return false;
        const auto isDown = [](int k) { return (GetKeyState(k) & 0x8000) != 0; };
        // AltGr types letters.
        if (isDown(VK_RMENU) && isDown(VK_LCONTROL)) return false;
        const quint32 bits = quint32(value(a, &edge::KeyArgs::get_KeyEventLParam)), code = value(a, &edge::KeyArgs::get_VirtualKey);
        const Qt::KeyboardModifiers m = (isDown(VK_SHIFT) ? Qt::ShiftModifier : Qt::NoModifier) | (isDown(VK_CONTROL) ? Qt::ControlModifier : Qt::NoModifier) | (isDown(VK_MENU) ? Qt::AltModifier : Qt::NoModifier) | (isDown(VK_LWIN) || isDown(VK_RWIN) ? Qt::MetaModifier : Qt::NoModifier);
        const int k = (code >= 'A' && code <= 'Z') || (code >= '0' && code <= '9') ? int(code) : code >= VK_F1 && code <= VK_F24 ? int(Qt::Key_F1) + int(code - VK_F1) : code == VK_ESCAPE ? int(Qt::Key_Escape) : 0;
        QKeyEvent e(QEvent::KeyPress, k, m, (bits >> 16) & 0x1ff, code, 0, QString(), (bits >> 30) & 1);
        return onKey(e);
    }

    // MARK: Its state

    void applySize()
    {
        if (outer) outer.Size({float(size.width()), float(size.height())});
        if (!controller) return;
        if (controller3) controller3->put_RasterizationScale(ratio);
        controller->put_Bounds(RECT{corner.x(), corner.y(), corner.x() + size.width(), corner.y() + size.height()});
    }
    void applyPlace()
    {
        if (!controller) return;
        HWND w = helper;
        if (window && window->handle() && QGuiApplication::platformName() == u"windows") if (const auto h = reinterpret_cast<HWND>(window->winId()); IsWindow(h)) w = h;
        if (w != parent && SUCCEEDED(controller->put_ParentWindow(w))) parent = w;
        controller->put_Bounds(RECT{corner.x(), corner.y(), corner.x() + size.width(), corner.y() + size.height()});
        controller->NotifyParentWindowPositionChanged();
    }
    void applySound() { if (view) if (const auto v = view.try_as<edge::View8>()) v->put_IsMuted(isMuted || options.isSilent); }
    /// Films the page in its size of now, or rests.
    void shoot()
    {
        if (!controller) return;
        if (!isAwake) { if (film) film->stop(); return; }
        try {
            if (!film) film = std::make_unique<Film>([this](const QVideoFrame &f) { emit drawn(f); }, [this] { QMetaObject::invokeMethod(this, [this] { film.reset(); QTimer::singleShot(500, this, &WinPage::shoot); }, Qt::QueuedConnection); });
            film->start(outer, size);
        } catch (const winrt::hresult_error &e) {
            film.reset();
            if (++misses < 5) QTimer::singleShot(500, this, &WinPage::shoot); else give(problem(e.code()));
            return;
        }
        misses = 0;
    }

    const Options options;
    const std::wstring library;
    const std::shared_ptr<Alive> alive = std::make_shared<Alive>();
    std::vector<std::function<void()>> waiting;
    HWND helper = nullptr, parent = nullptr;
    QPointer<QWindow> window;
    QPoint corner;
    QSize size{960, 540};
    QUrl target;
    double ratio = 1, factor = 1;
    int misses = 0;
    bool isReady = false, isAwake = true, isMuted = false, offered = false, isErrorPage = false;
    com_ptr<edge::Environment3> environment;
    com_ptr<edge::Composition> composition;
    com_ptr<edge::Controller> controller;
    com_ptr<edge::Controller3> controller3;
    com_ptr<edge::View> view;
    comp::Compositor compositor{nullptr};
    comp::ContainerVisual outer{nullptr}, inner{nullptr};
    std::unique_ptr<Film> film;
};
bool WebPage::isInstalled() { return !edge::installed().empty(); }
std::unique_ptr<WebPage> WebPage::make(const Options &o)
{
    auto file = edge::installed();
    return file.empty() ? nullptr : std::make_unique<WinPage>(o, std::move(file));
}

} // namespace amvon
