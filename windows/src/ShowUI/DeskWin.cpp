#include "Desk.h"
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <windows.h>
#include <objbase.h>
#include <shlobj.h>

namespace amvon::desk::system {

void beep() { MessageBeep(MB_OK); }

static PIDLIST_ABSOLUTE place(const QString &path)
{
    PIDLIST_ABSOLUTE id = nullptr;
    const std::wstring name = QDir::toNativeSeparators(path).toStdWString();
    return SUCCEEDED(SHParseDisplayName(name.c_str(), nullptr, &id, 0, nullptr)) ? id : nullptr;
}
void reveal(const QStringList &paths)
{
    QHash<QString, QStringList> folders;
    for (const auto &p : paths) folders[QFileInfo(p).absolutePath()].append(p);
    for (auto f = folders.constBegin(); f != folders.constEnd(); ++f) {
        auto *folder = place(f.key());
        if (!folder) continue;
        QList<PIDLIST_ABSOLUTE> files;
        for (const auto &p : f.value()) if (auto *id = place(p)) files.append(id);
        QList<PCUITEMID_CHILD> names;
        for (auto *id : files) names.append(ILFindLastID(id));
        SHOpenFolderAndSelectItems(folder, UINT(names.size()), names.isEmpty() ? nullptr : names.constData(), 0);
        for (auto *id : files) CoTaskMemFree(id);
        CoTaskMemFree(folder);
    }
}

} // namespace amvon::desk::system
