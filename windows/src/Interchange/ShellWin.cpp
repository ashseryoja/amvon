#include "Shell.h"
#include <QDir>
#include <QFileInfo>
#include <string>
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>

namespace amvon::shell::system {

/// What File Explorer shows for a film. It may read from a slow disk, so this belongs into a thread of its own. Parts of File Explorer expect a thread that is theirs alone.
QImage picture(const QString &path, const QSize &size)
{
    const HRESULT began = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    QImage out;
    IShellItemImageFactory *factory = nullptr;
    const std::wstring name = QDir::toNativeSeparators(path).toStdWString();
    if (SUCCEEDED(SHCreateItemFromParsingName(name.c_str(), nullptr, IID_PPV_ARGS(&factory))) && factory) {
        HBITMAP bitmap = nullptr;
        const SIZE wanted = {size.width(), size.height()};
        // Only a real picture of the content: an icon says nothing the page does not say itself.
        if (SUCCEEDED(factory->GetImage(wanted, SIIGBF_THUMBNAILONLY | SIIGBF_BIGGERSIZEOK, &bitmap)) && bitmap) { out = QImage::fromHBITMAP(bitmap); DeleteObject(bitmap); }
        factory->Release();
    }
    if (SUCCEEDED(began)) CoUninitialize();
    return out;
}

} // namespace amvon::shell::system
