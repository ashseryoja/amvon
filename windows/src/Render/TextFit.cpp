#include "RichText.h"
#include "Core/Models.h"

namespace amvon {

TextFit::TextFit(const ProElement &e)
{
    using S = ProElement::Scaling;
    const auto t = RichText::styled(e);
    size = t.isEmpty() ? RichText::baseStyle(e).character.size : t.biggest();
    switch (e.textScaling()) {
    case S::None: case S::Container: break;
    case S::FontDown: fills = true; if (const auto v = e.smallestText()) smallest = qMin(*v, size); largest = size; break;
    case S::FontUp: fills = true; smallest = size; break;
    case S::FontBoth: fills = true; break;
    }
    for (const auto &r : t.runs) if (std::abs(r.style.character.size - size) > 0.01) isEven = false;
}
TextFit::TextFit(const StageLayoutSpec::Box &b)
{
    fills = b.fitsText; size = b.size;
    if (fills) { if (!b.growsText.value_or(false)) largest = b.size; smallest = b.smallest; }
}
static double stored(const TextFit &f) { return f.fills ? f.largest.value_or(f.smallest.value_or(f.size)) : f.size; }
void TextFit::put(ProElement &e) const
{
    using S = ProElement::Scaling;
    const TextFit old(e);
    const double all = stored(*this), k = all / old.size;
    if (std::abs(k - 1) > 1e-6 || (isEven && !old.isEven)) {
        const auto resize = [&](TextStyle &s) { s.character.size = isEven ? all : std::round(s.character.size * k * 10) / 10; };
        auto t = RichText::styled(e);
        auto base = RichText::baseStyle(e);
        t.apply(0, t.length(), resize);
        resize(base);
        t.store(e, base);
    }
    const auto mode = !fills ? e.textScaling() == S::Container ? S::Container : S::None : largest ? S::FontDown : smallest ? S::FontUp : S::FontBoth;
    if (e.textScaling() != mode) e.setTextScaling(mode);
    if (const auto least = fills && largest ? smallest : std::nullopt; e.smallestText() != least) e.setSmallestText(least);
}
void TextFit::put(StageLayoutSpec::Box &b) const
{
    b.fitsText = fills; b.size = stored(*this);
    b.growsText = fills && !largest ? std::optional(true) : std::nullopt;
    b.smallest = fills ? smallest : std::nullopt;
}
void TextFit::edit(ProElement &e, const std::function<void(TextFit &)> &change) { TextFit f(e); const auto old = f; change(f); if (!(f == old)) f.put(e); }
double TextFit::shown(const ProElement &e) { const TextLayout l(e); return l.text.isEmpty() ? TextFit(e).size : l.text.biggest(); }

} // namespace amvon
