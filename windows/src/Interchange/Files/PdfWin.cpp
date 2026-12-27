#include "Documents.h"
#include <QDir>
#include <QFileInfo>
#include <algorithm>
#include <cmath>
#include <string>
#include <windows.h>
#include <unknwn.h>
#include <objidl.h>
#include <shlwapi.h>
#include <shcore.h>
#include <winrt/Windows.Data.Pdf.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.UI.h>

namespace amvon {

namespace {
namespace pdf = winrt::Windows::Data::Pdf;
namespace streams = winrt::Windows::Storage::Streams;

/// Answers of the system are waited for, which it allows only in a thread without windows. Work here runs in such threads.
struct Apartment {
    bool mine = false;
    Apartment() { mine = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)); }
    ~Apartment() { if (mine) CoUninitialize(); }
};
struct System : PdfPages {
    Apartment apartment;
    pdf::PdfDocument doc{nullptr};
    ~System() override { doc = nullptr; }
    int count() const override { return int(doc.PageCount()); }
    QImage page(int i, double longest) override
    {
        try {
            const auto p = doc.GetPage(uint32_t(i));
            const auto s = p.Size(); // in 1/96 of an inch, already turned
            const double w = s.Width, h = s.Height;
            if (!(w > 0) || !(h > 0) || !std::isfinite(w) || !std::isfinite(h)) return {};
            const double k = (std::min)(longest / (std::max)(w, h), 8.0 * 72 / 96);
            pdf::PdfPageRenderOptions o;
            o.DestinationWidth(uint32_t((std::max)(1.0, std::round(w * k))));
            o.DestinationHeight(uint32_t((std::max)(1.0, std::round(h * k))));
            o.BackgroundColor(winrt::Windows::UI::Color{255, 255, 255, 255});
            streams::InMemoryRandomAccessStream out;
            p.RenderToStreamAsync(out, o).get();
            const uint64_t n = out.Size();
            if (n == 0 || n > (uint64_t(1) << 30)) return {};
            streams::DataReader r(out.GetInputStreamAt(0));
            const uint32_t got = r.LoadAsync(uint32_t(n)).get();
            QByteArray d(qsizetype(got), Qt::Uninitialized);
            r.ReadBytes(winrt::array_view<uint8_t>(reinterpret_cast<uint8_t *>(d.data()), got));
            return QImage::fromData(d);
        } catch (const winrt::hresult_error &) { return {}; }
    }
};
}
std::unique_ptr<PdfPages> PdfPages::open(const QString &path)
{
    const QString name = QFileInfo(path).fileName();
    if (!QFileInfo(path).isFile()) throw Failure(Failure::Kind::Missing, name);
    auto s = std::make_unique<System>();
    try {
        winrt::com_ptr<IStream> bytes;
        const std::wstring at = QDir::toNativeSeparators(path).toStdWString();
        winrt::check_hresult(SHCreateStreamOnFileEx(at.c_str(), STGM_READ | STGM_SHARE_DENY_WRITE, 0, FALSE, nullptr, bytes.put()));
        streams::IRandomAccessStream file{nullptr};
        winrt::check_hresult(CreateRandomAccessStreamOverStream(bytes.get(), BSOS_DEFAULT, winrt::guid_of<streams::IRandomAccessStream>(), winrt::put_abi(file)));
        s->doc = pdf::PdfDocument::LoadFromStreamAsync(file).get();
    } catch (const winrt::hresult_error &e) {
        throw Failure(e.code() == HRESULT_FROM_WIN32(ERROR_WRONG_PASSWORD) ? Failure::Kind::Locked : Failure::Kind::Unreadable, name);
    }
    if (!s->doc) throw Failure(Failure::Kind::Unreadable, name);
    return s;
}

} // namespace amvon
