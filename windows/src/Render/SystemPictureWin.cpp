#include "SystemPicture.h"
#include <QDir>
#include <QScopeGuard>
#include <windows.h>
#include <objbase.h>
#include <wincodec.h>
#include <wrl/client.h>

namespace amvon {
/// By the Windows Imaging Component: everything Photos can show, HEIC and AVIF too when their extensions are installed.
QImage systemPicture(const QString &path, int most)
{
    using Microsoft::WRL::ComPtr;
    const HRESULT begun = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const auto end = qScopeGuard([begun] { if (SUCCEEDED(begun)) CoUninitialize(); });
    ComPtr<IWICImagingFactory> factory;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)))) return {};
    const std::wstring name = QDir::toNativeSeparators(path).toStdWString();
    ComPtr<IWICBitmapDecoder> decoder;
    if (FAILED(factory->CreateDecoderFromFilename(name.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder))) return {};
    ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(decoder->GetFrame(0, &frame))) return {};
    ComPtr<IWICBitmapSource> now = frame;
    UINT w = 0, h = 0;
    if (FAILED(now->GetSize(&w, &h)) || !w || !h) return {};
    if (int(qMax(w, h)) > most) {
        const double k = double(most) / qMax(w, h);
        ComPtr<IWICBitmapScaler> scaler;
        if (SUCCEEDED(factory->CreateBitmapScaler(&scaler)) && SUCCEEDED(scaler->Initialize(now.Get(), qMax(1u, UINT(w * k)), qMax(1u, UINT(h * k)), WICBitmapInterpolationModeFant))) now = scaler;
    }
    // The way the camera was held. Decoders of HEIC turn the picture themselves and leave the note at 1.
    ComPtr<IWICMetadataQueryReader> notes;
    if (SUCCEEDED(frame->GetMetadataQueryReader(&notes))) {
        PROPVARIANT v;
        PropVariantInit(&v);
        for (const wchar_t *place : {L"/app1/ifd/{ushort=274}", L"/ifd/{ushort=274}"}) {
            if (FAILED(notes->GetMetadataByName(place, &v))) continue;
            const int held = v.vt == VT_UI2 ? v.uiVal : 1;
            PropVariantClear(&v);
            static const WICBitmapTransformOptions turns[] = {WICBitmapTransformRotate0, WICBitmapTransformRotate0, WICBitmapTransformFlipHorizontal, WICBitmapTransformRotate180, WICBitmapTransformFlipVertical,
                WICBitmapTransformOptions(WICBitmapTransformRotate270 | WICBitmapTransformFlipHorizontal), WICBitmapTransformRotate90, WICBitmapTransformOptions(WICBitmapTransformRotate90 | WICBitmapTransformFlipHorizontal), WICBitmapTransformRotate270};
            if (held > 1 && held <= 8) {
                // Turning reads the picture in any order, which many decoders are slow at.
                ComPtr<IWICBitmap> kept;
                ComPtr<IWICBitmapFlipRotator> turn;
                if (SUCCEEDED(factory->CreateBitmapFromSource(now.Get(), WICBitmapCacheOnLoad, &kept)) && SUCCEEDED(factory->CreateBitmapFlipRotator(&turn)) && SUCCEEDED(turn->Initialize(kept.Get(), turns[held]))) now = turn;
            }
            break;
        }
    }
    ComPtr<IWICFormatConverter> plain;
    if (FAILED(factory->CreateFormatConverter(&plain)) || FAILED(plain->Initialize(now.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) || FAILED(plain->GetSize(&w, &h))) return {};
    QImage o(int(w), int(h), QImage::Format_ARGB32_Premultiplied);
    if (o.isNull() || FAILED(plain->CopyPixels(nullptr, UINT(o.bytesPerLine()), UINT(o.sizeInBytes()), o.bits()))) return {};
    return o;
}
}
