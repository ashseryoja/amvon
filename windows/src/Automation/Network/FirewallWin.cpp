#include "Firewall.h"
#include <QCoreApplication>
#include <QDir>
#include <QString>
#include <windows.h>
#include <netfw.h>
#include <objbase.h>
#include <oleauto.h>
#include <shellapi.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace amvon::firewall {

namespace {

struct Com {
    HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ~Com() { if (SUCCEEDED(result)) CoUninitialize(); }
};
QString taken(BSTR s)
{
    const QString r = s ? QString::fromWCharArray(s, int(SysStringLen(s))) : QString();
    SysFreeString(s);
    return r;
}
/// A path as rules store it: with variables like %ProgramFiles%, in letters of any case.
QString plain(const QString &path)
{
    wchar_t out[2048] = {};
    const DWORD n = ExpandEnvironmentStringsW(reinterpret_cast<const wchar_t *>(path.utf16()), out, 2048);
    return QDir::fromNativeSeparators(n > 0 && n <= 2048 ? QString::fromWCharArray(out) : path);
}

} // namespace

FirewallState state()
{
    FirewallState s;
    const Com com;

    ComPtr<INetFwPolicy2> policy;
    if (FAILED(CoCreateInstance(__uuidof(NetFwPolicy2), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&policy)))) return s;
    long profiles = 0;
    policy->get_CurrentProfileTypes(&profiles);
    s.isPublic = profiles & NET_FW_PROFILE2_PUBLIC;

    ComPtr<INetFwRules> rules;
    ComPtr<IUnknown> unknown;
    ComPtr<IEnumVARIANT> each;
    if (FAILED(policy->get_Rules(&rules)) || FAILED(rules->get__NewEnum(&unknown)) || FAILED(unknown.As(&each))) return s;
    const QString program = QCoreApplication::applicationFilePath();
    long allowed = 0, blocked = 0;
    for (;;) {
        VARIANT v;
        VariantInit(&v);
        ULONG got = 0;
        if (each->Next(1, &v, &got) != S_OK || got == 0) break;
        ComPtr<INetFwRule> rule;
        if (v.vt == VT_DISPATCH && v.pdispVal) v.pdispVal->QueryInterface(IID_PPV_ARGS(&rule));
        VariantClear(&v);
        if (!rule) continue;
        BSTR name = nullptr;
        if (FAILED(rule->get_ApplicationName(&name)) || !name) continue;
        if (plain(taken(name)).compare(program, Qt::CaseInsensitive) != 0) continue;
        VARIANT_BOOL on = VARIANT_FALSE;
        NET_FW_RULE_DIRECTION direction = NET_FW_RULE_DIR_OUT;
        NET_FW_ACTION action = NET_FW_ACTION_BLOCK;
        long where = 0;
        rule->get_Enabled(&on);
        rule->get_Direction(&direction);
        rule->get_Action(&action);
        rule->get_Profiles(&where);
        if (on == VARIANT_FALSE || direction != NET_FW_RULE_DIR_IN) continue;
        (action == NET_FW_ACTION_ALLOW ? allowed : blocked) |= where;
    }
    // A rule that blocks wins over one that allows.
    s.rule = blocked & profiles ? FirewallState::Rule::Blocked : allowed ? FirewallState::Rule::Allowed : blocked ? FirewallState::Rule::Blocked : FirewallState::Rule::NotAsked;
    s.fits = s.rule != FirewallState::Rule::Allowed || (allowed & profiles);

    // With the firewall switched off for the network in use nothing is kept away.
    bool off = profiles != 0;
    for (const auto p : {NET_FW_PROFILE2_DOMAIN, NET_FW_PROFILE2_PRIVATE, NET_FW_PROFILE2_PUBLIC}) {
        VARIANT_BOOL on = VARIANT_TRUE;
        if ((profiles & p) && SUCCEEDED(policy->get_FirewallEnabled(p, &on)) && on != VARIANT_FALSE) off = false;
    }
    if (off) return {FirewallState::Rule::Allowed, s.isPublic, true};
    return s;
}
void openSettings() { ShellExecuteW(nullptr, L"open", L"control.exe", L"/name Microsoft.WindowsFirewall /page pageConfigureApps", nullptr, SW_SHOWNORMAL); }
void openNetworkSettings() { ShellExecuteW(nullptr, L"open", L"ms-settings:network-status", nullptr, nullptr, SW_SHOWNORMAL); }

} // namespace amvon::firewall
