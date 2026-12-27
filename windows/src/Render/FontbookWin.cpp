#include "Fontbook.h"
#include <dwrite.h>
#include <vector>

// The names of all fonts from the list DirectWrite keeps, without opening their files.

namespace amvon::fontbook {
namespace {
template<class T> struct Held {
    T *p = nullptr;
    Held() = default;
    Held(const Held &) = delete;
    Held &operator=(const Held &) = delete;
    ~Held() { if (p) p->Release(); }
    T *operator->() const { return p; }
};
QStringList textsOf(IDWriteLocalizedStrings *s)
{
    QStringList l;
    const UINT32 count = s ? s->GetCount() : 0;
    for (UINT32 i = 0; i < count; ++i) {
        UINT32 length = 0;
        if (FAILED(s->GetStringLength(i, &length)) || length == 0) continue;
        std::vector<wchar_t> buffer(size_t(length) + 1, L'\0');
        if (SUCCEEDED(s->GetString(i, buffer.data(), length + 1))) l.append(QString::fromWCharArray(buffer.data(), qsizetype(length)));
    }
    return l;
}
}

QHash<QString, QStringList> systemPlaces()
{
    QHash<QString, QStringList> places;
    Held<IDWriteFactory> factory;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown **>(&factory.p))) || !factory.p) return places;
    Held<IDWriteFontCollection> fonts;
    if (FAILED(factory->GetSystemFontCollection(&fonts.p, FALSE)) || !fonts.p) return places;
    const UINT32 count = fonts->GetFontFamilyCount();
    for (UINT32 n = 0; n < count; ++n) {
        Held<IDWriteFontFamily> family;
        if (FAILED(fonts->GetFontFamily(n, &family.p)) || !family.p) continue;
        Held<IDWriteLocalizedStrings> names;
        if (FAILED(family->GetFamilyNames(&names.p))) continue;
        const QStringList called = textsOf(names.p);
        const UINT32 faces = family->GetFontCount();
        for (UINT32 i = 0; i < faces; ++i) {
            Held<IDWriteFont> font;
            if (FAILED(family->GetFont(i, &font.p)) || !font.p || font->GetSimulations() != DWRITE_FONT_SIMULATIONS_NONE) continue;
            for (const DWRITE_INFORMATIONAL_STRING_ID kind : {DWRITE_INFORMATIONAL_STRING_POSTSCRIPT_NAME, DWRITE_INFORMATIONAL_STRING_FULL_NAME}) {
                Held<IDWriteLocalizedStrings> texts;
                BOOL exists = FALSE;
                if (FAILED(font->GetInformationalStrings(kind, &texts.p, &exists)) || !exists) continue;
                for (const auto &t : textsOf(texts.p)) { auto &l = places[t.toLower()]; for (const auto &f : called) if (!l.contains(f)) l.append(f); }
            }
        }
    }
    return places;
}

} // namespace amvon::fontbook
