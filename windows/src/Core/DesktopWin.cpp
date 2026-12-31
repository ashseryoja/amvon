#include "Desktop.h"
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QThread>
#include <string>
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>

namespace amvon::desktop::system {

void beep() { MessageBeep(MB_OK); }

static PIDLIST_ABSOLUTE place(const QString &path)
{
    PIDLIST_ABSOLUTE id = nullptr;
    const std::wstring name = QDir::toNativeSeparators(path).toStdWString();
    return SUCCEEDED(SHParseDisplayName(name.c_str(), nullptr, &id, 0, nullptr)) ? id : nullptr;
}
static void open(const QString &folder)
{
    auto *id = place(folder);
    if (!id) return;
    SHELLEXECUTEINFOW e = {};
    e.cbSize = sizeof(e); e.fMask = SEE_MASK_INVOKEIDLIST; e.lpIDList = id; e.nShow = SW_SHOWNORMAL;
    ShellExecuteExW(&e);
    CoTaskMemFree(id);
}
static void select(const QString &in, const QStringList &paths)
{
    auto *folder = place(in);
    if (!folder) return;
    QList<PIDLIST_ABSOLUTE> files;
    for (const auto &p : paths) if (auto *id = place(p)) files.append(id);
    QList<PCUITEMID_CHILD> names;
    for (auto *id : files) names.append(ILFindLastID(id));
    SHOpenFolderAndSelectItems(folder, UINT(names.size()), names.isEmpty() ? nullptr : names.data(), 0);
    for (auto *id : files) CoTaskMemFree(id);
    CoTaskMemFree(folder);
}
void reveal(const QStringList &paths)
{
    // File Explorer takes its time with folders of a network, so it is asked elsewhere.
    auto *t = QThread::create([paths] {
        if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE))) return;
        if (paths.size() == 1 && QFileInfo(paths[0]).isDir()) open(paths[0]);
        else {
            QHash<QString, QStringList> folders;
            for (const auto &p : paths) folders[QFileInfo(p).absolutePath()].append(p);
            for (auto f = folders.constBegin(); f != folders.constEnd(); ++f) select(f.key(), f.value());
        }
        CoUninitialize();
    });
    QObject::connect(t, &QThread::finished, t, &QObject::deleteLater);
    t->start();
}

} // namespace amvon::desktop::system
