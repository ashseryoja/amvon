#pragma once
// What the browser uses of the COM interfaces of WebView2, written down after their documentation, so that no library of Microsoft has to be added to the program.
// Only the order of the functions counts. Those that are not used here are named without their arguments: they hold a place.
#include <windows.h>
#include <objbase.h>
#include <unknwn.h>
#include <atomic>
#include <cwchar>
#include <functional>
#include <string>
#include <utility>

namespace amvon::edge {

using Token = INT64;
struct Color { BYTE a, r, g, b; };

#define AMVON_ID(id) __declspec(uuid(id)) __declspec(novtable)
#define AMVON_CALL(name, ...) virtual HRESULT STDMETHODCALLTYPE name(__VA_ARGS__) = 0;
#define AMVON_PLACE(name) virtual HRESULT STDMETHODCALLTYPE name() = 0;
#define AMVON_EVENT(name) virtual HRESULT STDMETHODCALLTYPE add_##name(IUnknown *handler, Token *token) = 0; virtual HRESULT STDMETHODCALLTYPE remove_##name(Token token) = 0;
#define AMVON_PLACE2(name) AMVON_PLACE(get_##name) AMVON_PLACE(put_##name)

// MARK: What comes with an event

struct Deferral : IUnknown { AMVON_PLACE(Complete) };
struct StartingArgs : IUnknown { AMVON_CALL(get_Uri, LPWSTR *v) AMVON_CALL(get_IsUserInitiated, BOOL *v) AMVON_CALL(get_IsRedirected, BOOL *v) AMVON_PLACE(get_RequestHeaders) AMVON_CALL(get_Cancel, BOOL *v) AMVON_CALL(put_Cancel, BOOL v) AMVON_CALL(get_NavigationId, UINT64 *v) };
struct CompletedArgs : IUnknown { AMVON_CALL(get_IsSuccess, BOOL *v) AMVON_CALL(get_WebErrorStatus, int *v) AMVON_CALL(get_NavigationId, UINT64 *v) };
struct ContentArgs : IUnknown { AMVON_CALL(get_IsErrorPage, BOOL *v) AMVON_CALL(get_NavigationId, UINT64 *v) };
struct MessageArgs : IUnknown { AMVON_CALL(get_Source, LPWSTR *v) AMVON_CALL(get_WebMessageAsJson, LPWSTR *v) AMVON_CALL(TryGetWebMessageAsString, LPWSTR *v) };
struct NewWindowArgs : IUnknown { AMVON_CALL(get_Uri, LPWSTR *v) AMVON_PLACE(put_NewWindow) AMVON_PLACE(get_NewWindow) AMVON_CALL(put_Handled, BOOL v) AMVON_CALL(get_Handled, BOOL *v) };
struct FailedArgs : IUnknown { AMVON_CALL(get_ProcessFailedKind, int *v) };
struct DialogArgs : IUnknown { AMVON_CALL(get_Uri, LPWSTR *v) AMVON_CALL(get_Kind, int *v) AMVON_CALL(get_Message, LPWSTR *v) AMVON_PLACE(Accept) AMVON_CALL(get_DefaultText, LPWSTR *v) AMVON_CALL(get_ResultText, LPWSTR *v) AMVON_CALL(put_ResultText, LPCWSTR v) AMVON_CALL(GetDeferral, Deferral **v) };
struct DownloadArgs : IUnknown { AMVON_PLACE(get_DownloadOperation) AMVON_CALL(get_Cancel, BOOL *v) AMVON_CALL(put_Cancel, BOOL v) AMVON_CALL(get_ResultFilePath, LPWSTR *v) AMVON_CALL(put_ResultFilePath, LPCWSTR v) AMVON_CALL(get_Handled, BOOL *v) AMVON_CALL(put_Handled, BOOL v) };
struct KeyArgs : IUnknown { AMVON_CALL(get_KeyEventKind, int *v) AMVON_CALL(get_VirtualKey, UINT *v) AMVON_CALL(get_KeyEventLParam, INT *v) AMVON_PLACE(get_PhysicalKeyStatus) AMVON_CALL(get_Handled, BOOL *v) AMVON_CALL(put_Handled, BOOL v) };

// MARK: The page

struct Settings : IUnknown {
    AMVON_CALL(get_IsScriptEnabled, BOOL *v) AMVON_CALL(put_IsScriptEnabled, BOOL v)
    AMVON_CALL(get_IsWebMessageEnabled, BOOL *v) AMVON_CALL(put_IsWebMessageEnabled, BOOL v)
    AMVON_CALL(get_AreDefaultScriptDialogsEnabled, BOOL *v) AMVON_CALL(put_AreDefaultScriptDialogsEnabled, BOOL v)
    AMVON_CALL(get_IsStatusBarEnabled, BOOL *v) AMVON_CALL(put_IsStatusBarEnabled, BOOL v)
    AMVON_CALL(get_AreDevToolsEnabled, BOOL *v) AMVON_CALL(put_AreDevToolsEnabled, BOOL v)
    AMVON_CALL(get_AreDefaultContextMenusEnabled, BOOL *v) AMVON_CALL(put_AreDefaultContextMenusEnabled, BOOL v)
    AMVON_CALL(get_AreHostObjectsAllowed, BOOL *v) AMVON_CALL(put_AreHostObjectsAllowed, BOOL v)
    AMVON_CALL(get_IsZoomControlEnabled, BOOL *v) AMVON_CALL(put_IsZoomControlEnabled, BOOL v)
    AMVON_CALL(get_IsBuiltInErrorPageEnabled, BOOL *v) AMVON_CALL(put_IsBuiltInErrorPageEnabled, BOOL v)
};
struct Settings2 : Settings { AMVON_CALL(get_UserAgent, LPWSTR *v) AMVON_CALL(put_UserAgent, LPCWSTR v) };
struct AMVON_ID("fdb5ab74-af33-4854-84f0-0a631deb5eba") Settings3 : Settings2 { AMVON_CALL(get_AreBrowserAcceleratorKeysEnabled, BOOL *v) AMVON_CALL(put_AreBrowserAcceleratorKeysEnabled, BOOL v) };

struct Profile : IUnknown { AMVON_PLACE(get_ProfileName) AMVON_PLACE(get_IsInPrivateModeEnabled) AMVON_PLACE(get_ProfilePath) AMVON_PLACE2(DefaultDownloadFolderPath) AMVON_PLACE2(PreferredColorScheme) };
struct AMVON_ID("fa740d4b-5eae-4344-a8ad-74be31925397") Profile2 : Profile { AMVON_PLACE(ClearBrowsingData) AMVON_PLACE(ClearBrowsingDataInTimeRange) AMVON_CALL(ClearBrowsingDataAll, IUnknown *handler) };

struct AMVON_ID("76eceacb-0462-4d94-ac83-423a6793775e") View : IUnknown {
    AMVON_CALL(get_Settings, Settings **v) AMVON_CALL(get_Source, LPWSTR *v) AMVON_CALL(Navigate, LPCWSTR v) AMVON_PLACE(NavigateToString)
    AMVON_EVENT(NavigationStarting) AMVON_EVENT(ContentLoading) AMVON_EVENT(SourceChanged) AMVON_EVENT(HistoryChanged) AMVON_EVENT(NavigationCompleted)
    AMVON_EVENT(FrameNavigationStarting) AMVON_EVENT(FrameNavigationCompleted) AMVON_EVENT(ScriptDialogOpening) AMVON_EVENT(PermissionRequested) AMVON_EVENT(ProcessFailed)
    AMVON_CALL(AddScriptToExecuteOnDocumentCreated, LPCWSTR script, IUnknown *handler) AMVON_PLACE(RemoveScriptToExecuteOnDocumentCreated) AMVON_CALL(ExecuteScript, LPCWSTR script, IUnknown *handler)
    AMVON_PLACE(CapturePreview) AMVON_PLACE(Reload) AMVON_PLACE(PostWebMessageAsJson) AMVON_PLACE(PostWebMessageAsString) AMVON_EVENT(WebMessageReceived)
    AMVON_PLACE(CallDevToolsProtocolMethod) AMVON_PLACE(get_BrowserProcessId) AMVON_CALL(get_CanGoBack, BOOL *v) AMVON_CALL(get_CanGoForward, BOOL *v) AMVON_PLACE(GoBack) AMVON_PLACE(GoForward)
    AMVON_PLACE(GetDevToolsProtocolEventReceiver) AMVON_PLACE(Stop) AMVON_EVENT(NewWindowRequested) AMVON_EVENT(DocumentTitleChanged) AMVON_CALL(get_DocumentTitle, LPWSTR *v)
    AMVON_PLACE(AddHostObjectToScript) AMVON_PLACE(RemoveHostObjectFromScript) AMVON_PLACE(OpenDevToolsWindow) AMVON_EVENT(ContainsFullScreenElementChanged) AMVON_PLACE(get_ContainsFullScreenElement)
    AMVON_EVENT(WebResourceRequested) AMVON_PLACE(AddWebResourceRequestedFilter) AMVON_PLACE(RemoveWebResourceRequestedFilter) AMVON_EVENT(WindowCloseRequested)
};
struct View2 : View { AMVON_EVENT(WebResourceResponseReceived) AMVON_PLACE(NavigateWithWebResourceRequest) AMVON_EVENT(DOMContentLoaded) AMVON_PLACE(get_CookieManager) AMVON_PLACE(get_Environment) };
struct View3 : View2 { AMVON_PLACE(TrySuspend) AMVON_PLACE(Resume) AMVON_PLACE(get_IsSuspended) AMVON_PLACE(SetVirtualHostNameToFolderMapping) AMVON_PLACE(ClearVirtualHostNameToFolderMapping) };
struct AMVON_ID("20d02d59-6df2-42dc-bd06-f98a694b1302") View4 : View3 { AMVON_EVENT(FrameCreated) AMVON_EVENT(DownloadStarting) };
struct View5 : View4 { AMVON_EVENT(ClientCertificateRequested) };
struct View6 : View5 { AMVON_PLACE(OpenTaskManagerWindow) };
struct View7 : View6 { AMVON_PLACE(PrintToPdf) };
struct AMVON_ID("e9632730-6e1e-43ab-b7b8-7b2c9e62e094") View8 : View7 { AMVON_EVENT(IsMutedChanged) AMVON_CALL(get_IsMuted, BOOL *v) AMVON_CALL(put_IsMuted, BOOL v) AMVON_EVENT(IsDocumentPlayingAudioChanged) AMVON_PLACE(get_IsDocumentPlayingAudio) };
struct View9 : View8 { AMVON_EVENT(IsDefaultDownloadDialogOpenChanged) AMVON_PLACE(get_IsDefaultDownloadDialogOpen) AMVON_PLACE(OpenDefaultDownloadDialog) AMVON_PLACE(CloseDefaultDownloadDialog) AMVON_PLACE2(DefaultDownloadDialogCornerAlignment) AMVON_PLACE2(DefaultDownloadDialogMargin) };
struct View10 : View9 { AMVON_EVENT(BasicAuthenticationRequested) };
struct View11 : View10 { AMVON_PLACE(CallDevToolsProtocolMethodForSession) AMVON_EVENT(ContextMenuRequested) };
struct View12 : View11 { AMVON_EVENT(StatusBarTextChanged) AMVON_PLACE(get_StatusBarText) };
struct AMVON_ID("f75f09a8-667e-4983-88d6-c8773f315e84") View13 : View12 { AMVON_CALL(get_Profile, Profile **v) };

// MARK: Its place

struct AMVON_ID("4d00c0d1-9434-4eb6-8078-8697a560334f") Controller : IUnknown {
    AMVON_CALL(get_IsVisible, BOOL *v) AMVON_CALL(put_IsVisible, BOOL v) AMVON_CALL(get_Bounds, RECT *v) AMVON_CALL(put_Bounds, RECT v) AMVON_CALL(get_ZoomFactor, double *v) AMVON_CALL(put_ZoomFactor, double v)
    AMVON_EVENT(ZoomFactorChanged) AMVON_PLACE(SetBoundsAndZoomFactor) AMVON_CALL(MoveFocus, int reason) AMVON_EVENT(MoveFocusRequested) AMVON_EVENT(GotFocus) AMVON_EVENT(LostFocus) AMVON_EVENT(AcceleratorKeyPressed)
    AMVON_CALL(get_ParentWindow, HWND *v) AMVON_CALL(put_ParentWindow, HWND v) AMVON_PLACE(NotifyParentWindowPositionChanged) AMVON_PLACE(Close) AMVON_CALL(get_CoreWebView2, View **v)
};
struct Controller2 : Controller { AMVON_CALL(get_DefaultBackgroundColor, Color *v) AMVON_CALL(put_DefaultBackgroundColor, Color v) };
struct AMVON_ID("f9614724-5d2b-41dc-aef7-73d62b51543b") Controller3 : Controller2 {
    AMVON_CALL(get_RasterizationScale, double *v) AMVON_CALL(put_RasterizationScale, double v) AMVON_CALL(get_ShouldDetectMonitorScaleChanges, BOOL *v) AMVON_CALL(put_ShouldDetectMonitorScaleChanges, BOOL v)
    AMVON_EVENT(RasterizationScaleChanged) AMVON_CALL(get_BoundsMode, int *v) AMVON_CALL(put_BoundsMode, int v)
};
struct AMVON_ID("3df9b733-b9ae-4a15-86b4-eb9ee9826469") Composition : IUnknown {
    AMVON_CALL(get_RootVisualTarget, IUnknown **v) AMVON_CALL(put_RootVisualTarget, IUnknown *v) AMVON_CALL(SendMouseInput, int kind, int keys, UINT32 data, POINT at) AMVON_PLACE(SendPointerInput)
    AMVON_CALL(get_Cursor, HCURSOR *v) AMVON_CALL(get_SystemCursorId, UINT32 *v) AMVON_EVENT(CursorChanged)
};

// MARK: The engine

struct AMVON_ID("b96d755e-0319-4e92-a296-23436f46a1fc") Environment : IUnknown { AMVON_PLACE(CreateCoreWebView2Controller) AMVON_PLACE(CreateWebResourceResponse) AMVON_CALL(get_BrowserVersionString, LPWSTR *v) AMVON_EVENT(NewBrowserVersionAvailable) };
struct Environment2 : Environment { AMVON_PLACE(CreateWebResourceRequest) };
struct AMVON_ID("80a22ae3-be7c-4ce2-afe1-5a50056cdeeb") Environment3 : Environment2 { AMVON_CALL(CreateCoreWebView2CompositionController, HWND parent, IUnknown *handler) AMVON_PLACE(CreateCoreWebView2PointerInfo) };
struct AMVON_ID("2fde08a8-1e9a-4766-8c05-95a9ceb9d1c5") EnvironmentOptions : IUnknown {
    AMVON_CALL(get_AdditionalBrowserArguments, LPWSTR *v) AMVON_CALL(put_AdditionalBrowserArguments, LPCWSTR v) AMVON_CALL(get_Language, LPWSTR *v) AMVON_CALL(put_Language, LPCWSTR v)
    AMVON_CALL(get_TargetCompatibleBrowserVersion, LPWSTR *v) AMVON_CALL(put_TargetCompatibleBrowserVersion, LPCWSTR v) AMVON_CALL(get_AllowSingleSignOnUsingOSPrimaryAccount, BOOL *v) AMVON_CALL(put_AllowSingleSignOnUsingOSPrimaryAccount, BOOL v)
};

#undef AMVON_CALL
#undef AMVON_PLACE
#undef AMVON_PLACE2
#undef AMVON_EVENT

// MARK: Objects of ours

/// Kinds of handlers, by what they are asked for.
inline constexpr GUID environmentReady{0x4e8a3389, 0xc9d8, 0x4bd2, {0xb6, 0xb5, 0x12, 0x4f, 0xee, 0x6c, 0xc1, 0x4d}}, controllerReady{0x02fab84b, 0x1428, 0x4fb7, {0xad, 0x45, 0x1b, 0x2e, 0x64, 0x73, 0x61, 0x84}},
    starting{0x9adbe429, 0xf36d, 0x432b, {0x9d, 0xdc, 0xf8, 0x88, 0x1f, 0xbd, 0x76, 0xe3}}, contentLoading{0x364471e7, 0xf2be, 0x4910, {0xbd, 0xba, 0xd7, 0x20, 0x77, 0xd5, 0x1c, 0x4b}},
    sourceChanged{0x3c067f9f, 0x5388, 0x4772, {0x8b, 0x48, 0x79, 0xf7, 0xef, 0x1a, 0xb3, 0x7c}}, historyMoved{0xc79a420c, 0xefd9, 0x4058, {0x92, 0x95, 0x3e, 0x8b, 0x4b, 0xca, 0xb6, 0x45}},
    completed{0xd33a35bf, 0x1c49, 0x4f98, {0x93, 0xab, 0x00, 0x6e, 0x05, 0x33, 0xfe, 0x1c}}, dialogOpening{0xef381bf9, 0xafa8, 0x4e37, {0x91, 0xc4, 0x8a, 0xc4, 0x85, 0x24, 0xbd, 0xfb}},
    processFailed{0x79e0aea4, 0x990b, 0x42d9, {0xaa, 0x1d, 0x0f, 0xcc, 0x2e, 0x5b, 0xc7, 0xf1}}, messageReceived{0x57213f19, 0x00e6, 0x49fa, {0x8e, 0x07, 0x89, 0x8e, 0xa0, 0x1e, 0xcb, 0xd2}},
    newWindow{0xd4c185fe, 0xc81c, 0x4989, {0x97, 0xaf, 0x2d, 0x3f, 0xa7, 0xab, 0x56, 0x51}}, titleMoved{0xf5f2b923, 0x953e, 0x4042, {0x9f, 0x95, 0xf3, 0xa1, 0x18, 0xe1, 0xaf, 0xd4}},
    downloadStarting{0xefedc989, 0xc396, 0x41ca, {0x83, 0xf7, 0x07, 0xf8, 0x45, 0xa5, 0x57, 0x24}}, keyPressed{0xb29c7e28, 0xfa79, 0x41a8, {0x8e, 0x44, 0x65, 0x81, 0x1c, 0x76, 0xdc, 0xb2}},
    cursorMoved{0x9da43ccc, 0x26e1, 0x4dad, {0xb5, 0x6c, 0xd8, 0x96, 0x1c, 0x94, 0xc5, 0x71}}, focusChanged{0x05ea24bd, 0x6452, 0x4926, {0x90, 0x14, 0x4b, 0x82, 0xb4, 0x98, 0x13, 0x5d}},
    scriptAdded{0xb99369f3, 0x9b11, 0x47b5, {0xbc, 0x6f, 0x8e, 0x78, 0x95, 0xfc, 0xea, 0x17}}, dataCleared{0xe9710a06, 0x1d1d, 0x49b2, {0x82, 0x34, 0x22, 0x6f, 0x35, 0x84, 0x6a, 0xe5}};

/// Every answer and every event of the engine arrives at an object with one function.
template<class... A> struct Handler : IUnknown { virtual HRESULT STDMETHODCALLTYPE Invoke(A... a) = 0; };
template<class... A> class Call final : public Handler<A...> {
public:
    Call(const GUID &kind, std::function<void(A...)> f) : id(kind), run(std::move(f)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID what, void **out) override
    {
        if (!out) return E_POINTER;
        if (IsEqualGUID(what, id) || IsEqualGUID(what, __uuidof(IUnknown))) { *out = static_cast<IUnknown *>(this); AddRef(); return S_OK; }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++count; }
    ULONG STDMETHODCALLTYPE Release() override { const ULONG n = --count; if (n == 0) delete this; return n; }
    HRESULT STDMETHODCALLTYPE Invoke(A... a) override { run(a...); return S_OK; }
private:
    ~Call() = default;
    std::atomic<ULONG> count{1};
    const GUID id;
    const std::function<void(A...)> run;
};

inline LPWSTR copied(const std::wstring &s)
{
    auto *p = static_cast<LPWSTR>(CoTaskMemAlloc((s.size() + 1) * sizeof(wchar_t)));
    if (p) std::wmemcpy(p, s.c_str(), s.size() + 1);
    return p;
}
class OptionsOfOurs final : public EnvironmentOptions {
public:
    explicit OptionsOfOurs(std::wstring a) : arguments(std::move(a)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID what, void **out) override
    {
        if (!out) return E_POINTER;
        if (IsEqualGUID(what, __uuidof(EnvironmentOptions)) || IsEqualGUID(what, __uuidof(IUnknown))) { *out = static_cast<EnvironmentOptions *>(this); AddRef(); return S_OK; }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++count; }
    ULONG STDMETHODCALLTYPE Release() override { const ULONG n = --count; if (n == 0) delete this; return n; }
    HRESULT STDMETHODCALLTYPE get_AdditionalBrowserArguments(LPWSTR *v) override { return give(v, arguments); }
    HRESULT STDMETHODCALLTYPE put_AdditionalBrowserArguments(LPCWSTR) override { return E_NOTIMPL; }
    /// Nothing: the language of Windows.
    HRESULT STDMETHODCALLTYPE get_Language(LPWSTR *v) override { if (!v) return E_POINTER; *v = nullptr; return S_OK; }
    HRESULT STDMETHODCALLTYPE put_Language(LPCWSTR) override { return E_NOTIMPL; }
    /// The oldest one that has everything used here.
    HRESULT STDMETHODCALLTYPE get_TargetCompatibleBrowserVersion(LPWSTR *v) override { return give(v, L"107.0.1418.22"); }
    HRESULT STDMETHODCALLTYPE put_TargetCompatibleBrowserVersion(LPCWSTR) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE get_AllowSingleSignOnUsingOSPrimaryAccount(BOOL *v) override { if (!v) return E_POINTER; *v = FALSE; return S_OK; }
    HRESULT STDMETHODCALLTYPE put_AllowSingleSignOnUsingOSPrimaryAccount(BOOL) override { return E_NOTIMPL; }
private:
    ~OptionsOfOurs() = default;
    static HRESULT give(LPWSTR *v, const std::wstring &s) { if (!v) return E_POINTER; *v = copied(s); return *v ? S_OK : E_OUTOFMEMORY; }
    std::atomic<ULONG> count{1};
    const std::wstring arguments;
};

/// The part of the installed WebView2 Runtime that programs load. Empty when the computer has none.
inline std::wstring installed()
{
#if defined(_M_ARM64)
    const wchar_t *kind = L"arm64";
#elif defined(_M_IX86)
    const wchar_t *kind = L"x86";
#else
    const wchar_t *kind = L"x64";
#endif
    for (const HKEY root : {HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER}) {
        HKEY key = nullptr;
        if (RegOpenKeyExW(root, L"SOFTWARE\\Microsoft\\EdgeUpdate\\ClientState\\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}", 0, KEY_READ | KEY_WOW64_32KEY, &key) != ERROR_SUCCESS) continue;
        std::wstring folder(1024, L'\0');
        DWORD bytes = DWORD((folder.size() - 1) * sizeof(wchar_t)), type = 0;
        const LSTATUS s = RegQueryValueExW(key, L"EBWebView", nullptr, &type, reinterpret_cast<LPBYTE>(folder.data()), &bytes);
        RegCloseKey(key);
        if (s != ERROR_SUCCESS || type != REG_SZ) continue;
        folder.resize(std::wcslen(folder.c_str()));
        if (folder.empty()) continue;
        const std::wstring file = folder + L"\\EBWebView\\" + kind + L"\\EmbeddedBrowserWebView.dll";
        if (GetFileAttributesW(file.c_str()) != INVALID_FILE_ATTRIBUTES) return file;
    }
    return {};
}
/// Starts the engine; `ready` is told the outcome.
inline HRESULT start(const std::wstring &file, const std::wstring &folder, const std::wstring &arguments, IUnknown *ready)
{
    // It stays loaded: the engine keeps threads of its own in here.
    const HMODULE lib = LoadLibraryExW(file.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!lib) return HRESULT_FROM_WIN32(GetLastError());
    using Create = HRESULT(STDMETHODCALLTYPE *)(bool, int, PCWSTR, IUnknown *, IUnknown *);
    const auto create = reinterpret_cast<Create>(reinterpret_cast<void *>(GetProcAddress(lib, "CreateWebViewEnvironmentWithOptionsInternal")));
    if (!create) return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    auto *options = new OptionsOfOurs(arguments);
    const HRESULT r = create(true, 0, folder.c_str(), options, ready);
    options->Release();
    return r;
}

} // namespace amvon::edge
