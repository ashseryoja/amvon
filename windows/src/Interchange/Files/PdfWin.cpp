#include "Documents.h"
#include <QDir>
#include <QFileInfo>
#include <algorithm>
#include <cmath>
#include <future>
#include <string>
#include <thread>
#include <windows.h>
#include <unknwn.h>
#include <objbase.h>
#include <combaseapi.h>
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

/// The system reads a PDF in threads of its own and is waited for. A thread with windows must not wait: the file would be read through it,
/// and both would wait for each other for ever. So everything here happens in a thread without windows, whoever asks.
template<class F> auto apart(F f)
{
    static const bool ready = [] { CO_MTA_USAGE_COOKIE c = nullptr; return SUCCEEDED(CoIncrementMTAUsage(&c)); }();
    APTTYPE type = APTTYPE_STA;
    APTTYPEQUALIFIER how = APTTYPEQUALIFIER_NONE;
    if (ready && SUCCEEDED(CoGetApartmentType(&type, &how)) && type == APTTYPE_MTA) return f();
    std::packaged_task<decltype(f())()> task(std::move(f));
    auto answer = task.get_future();
    std::thread(std::move(task)).join();
    return answer.get();
}
struct System : PdfPages {
    pdf::PdfDocument doc{nullptr};
    ~System() override { apart([this] { doc = nullptr; }); }
    int count() const override { return apart([this] { return int(doc.PageCount()); }); }
    QImage page(int i, double longest) override { return apart([=, this] { return drawn(i, longest); }); }
    QImage drawn(int i, double longest) const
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
    apart([&] { try {
        winrt::com_ptr<IStream> bytes;
        const std::wstring at = QDir::toNativeSeparators(path).toStdWString();
        winrt::check_hresult(SHCreateStreamOnFileEx(at.c_str(), STGM_READ | STGM_SHARE_DENY_WRITE, 0, FALSE, nullptr, bytes.put()));
        streams::IRandomAccessStream file{nullptr};
        winrt::check_hresult(CreateRandomAccessStreamOverStream(bytes.get(), BSOS_DEFAULT, winrt::guid_of<streams::IRandomAccessStream>(), winrt::put_abi(file)));
        s->doc = pdf::PdfDocument::LoadFromStreamAsync(file).get();
    } catch (const winrt::hresult_error &e) {
        throw Failure(e.code() == HRESULT_FROM_WIN32(ERROR_WRONG_PASSWORD) ? Failure::Kind::Locked : Failure::Kind::Unreadable, name);
    } });
    if (!s->doc) throw Failure(Failure::Kind::Unreadable, name);
    return s;
}

} // namespace amvon
