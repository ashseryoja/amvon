#include "Pick.h"
#include <QDir>
#include <QFileInfo>
#include <QThread>
#include <string>
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>

void amvon::pick::system::reveal(const QString &path)
{
    // File Explorer takes its time with folders of a network, so it is asked elsewhere.
    auto *t = QThread::create([name = QDir::toNativeSeparators(path).toStdWString(), folder = QFileInfo(path).isDir()] {
        if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE))) return;
        PIDLIST_ABSOLUTE id = nullptr;
        if (SUCCEEDED(SHParseDisplayName(name.c_str(), nullptr, &id, 0, nullptr)) && id) {
            if (folder) { SHELLEXECUTEINFOW e = {}; e.cbSize = sizeof(e); e.fMask = SEE_MASK_INVOKEIDLIST; e.lpIDList = id; e.nShow = SW_SHOWNORMAL; ShellExecuteExW(&e); }
            else SHOpenFolderAndSelectItems(id, 0, nullptr, 0);
            CoTaskMemFree(id);
        }
        CoUninitialize();
    });
    QObject::connect(t, &QThread::finished, t, &QObject::deleteLater);
    t->start();
}
