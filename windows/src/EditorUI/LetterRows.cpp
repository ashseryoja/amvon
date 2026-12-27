#include "LetterRows.h"
#include <cmath>

namespace amvon::editor {

using E = ProElement;
static QString s(const char *key) { return QLatin1String(key); }

/// "color", "gradient", "cutOut", "other"
static QString kindOf(const std::optional<TextFill> &f)
{
    if (!f) return s("color");
    switch (f->kind) { case TextFill::Kind::Gradient: return s("gradient"); case TextFill::Kind::CutOut: return s("cutOut"); default: return s("other"); }
}
void addLetterRows(const std::function<void(const QString &, std::function<QVariant()>, std::function<void(const QVariant &)>)> &add, const StyleTarget &t)
{
    const auto shared = [t](auto get) { return common(t.styles(), get); };
    const auto style = [t](const char *name, bool paragraphs, auto f) { return [=](const QVariant &v) { t.style(QLatin1String(name), [=](TextStyle &x) { f(x, v); }, paragraphs); }; };

    // Font
    add(s("family"), [=] { return shown(shared([](const TextStyle &x) { return letters::family(x); })); }, [t](const QVariant &v) { const auto f = v.toString(); if (f.isEmpty()) return; rememberFont(f); t.style(QStringLiteral("Font"), [f](TextStyle &x) { letters::setFamily(x, f); }, false); });
    add(s("fontMissing"), [=] { const auto l = t.styles(); return std::any_of(l.begin(), l.end(), [](const TextStyle &x) { return !fontbook::isInstalled(x.character.font); }); }, {});
    add(s("faces"), [=]() -> QVariant {
        QVariantList out;
        if (const auto f = shared([](const TextStyle &x) { return letters::family(x); })) for (const auto &face : fontbook::faces(*f)) out.append(QVariantMap{{s("value"), face.name}, {s("title"), face.title}});
        return out;
    }, {});
    add(s("face"), [=] { const auto f = shared([](const TextStyle &x) { return x.character.font; }); return f && fontbook::isInstalled(*f) ? QVariant(*f) : QVariant(); }, style("Font style", false, [](TextStyle &x, const QVariant &v) { x.character.font = v.toString(); }));
    const auto every = [t](auto is) { const auto l = t.styles(); return !l.isEmpty() && std::all_of(l.begin(), l.end(), is); };
    add(s("bold"), [=] { return every([](const TextStyle &x) { return letters::isBold(x); }); }, style("Bold", false, [](TextStyle &x, const QVariant &v) { letters::setBold(x, v.toBool()); }));
    add(s("italic"), [=] { return every([](const TextStyle &x) { return letters::isItalic(x); }); }, style("Italic", false, [](TextStyle &x, const QVariant &v) { letters::setItalic(x, v.toBool()); }));
    add(s("underline"), [=] { return every([](const TextStyle &x) { return x.character.underline != 0; }); }, style("Underline", false, [](TextStyle &x, const QVariant &v) { x.character.underline = v.toBool() ? 1 : 0; }));
    add(s("strike"), [=] { return every([](const TextStyle &x) { return x.character.strike != 0; }); }, style("Strikethrough", false, [](TextStyle &x, const QVariant &v) { x.character.strike = v.toBool() ? 1 : 0; }));
    add(s("caps"), [=] { return shown(shared([](const TextStyle &x) { return x.character.caps; })); }, style("Capitals", false, [](TextStyle &x, const QVariant &v) { x.character.caps = E::Capitalization(v.toInt()); }));

    // Size: of chosen letters, or how the words of whole boxes fit
    add(s("letterSize"), [=] { return shown(shared([](const TextStyle &x) { return x.character.size; })); }, style("Text size", false, [](TextStyle &x, const QVariant &v) { letters::setSize(x, v.toDouble()); }));
    add(s("fit"), [=]() -> QVariant {
        const auto boxes = t.boxes();
        const auto f = common(boxes, [](const E &x) { return TextFit(x); });
        QVariantMap m{{s("known"), f.has_value()}, {s("fits"), std::none_of(boxes.begin(), boxes.end(), [](const E &x) { return TextLayout::overflows(x); })}};
        if (f) {
            m.insert(s("fills"), f->fills); m.insert(s("size"), f->size); m.insert(s("isEven"), f->isEven);
            m.insert(s("smallest"), f->smallest ? QVariant(*f->smallest) : QVariant()); m.insert(s("largest"), f->largest ? QVariant(*f->largest) : QVariant());
        }
        if (boxes.size() == 1) m.insert(s("shown"), TextFit::shown(boxes.first()));
        return m;
    }, [t](const QVariant &v) {
        const auto m = v.toMap();
        t.fit([m](TextFit &f) {
            const auto limit = [&](const char *key) { const auto x = m.value(QLatin1String(key)); return x.isValid() && !x.isNull() && !std::isnan(x.toDouble()) ? std::optional(x.toDouble()) : std::nullopt; };
            if (m.contains(s("fills"))) f.fills = m.value(s("fills")).toBool();
            if (m.contains(s("size"))) { f.size = m.value(s("size")).toDouble(); f.isEven = true; f.fills = false; }
            if (m.contains(s("smallest"))) f.setSmallest(limit("smallest"));
            if (m.contains(s("largest"))) f.setLargest(limit("largest"));
        });
    });

    // Colour
    add(s("letterFill"), [=]() -> QVariant { const auto f = shared([](const TextStyle &x) { return kindOf(x.character.fill); }); return f ? QVariant(*f) : QVariant(); }, [t](const QVariant &v) {
        const auto l = t.styles();
        const ProColor c = l.isEmpty() ? ProColor::white() : l.first().character.color;
        const QString k = v.toString();
        t.style(QStringLiteral("Letter colour"), [=](TextStyle &x) {
            auto &f = x.character.fill;
            if (k == s("color")) f = std::nullopt;
            else if (k == s("gradient")) { TextFill g; g.kind = TextFill::Kind::Gradient; g.gradient.angle = 270; g.gradient.stops = {{c, 0}, {ProColor(c.r * 0.45, c.g * 0.6, c.b * 0.8), 1}}; f = g; }
            else if (k == s("cutOut")) { TextFill g; g.kind = TextFill::Kind::CutOut; f = g; }
        }, false);
    });
    add(s("letterColor"), [=] { return shown(shared([](const TextStyle &x) { return x.character.color; })); }, style("Text colour", false, [](TextStyle &x, const QVariant &v) { x.character.color = colorFrom(v); x.character.fill = std::nullopt; }));
    const auto gradient = [=]() -> std::optional<TextFill> { const auto f = shared([](const TextStyle &x) { return x.character.fill; }); return f && *f && (*f)->kind == TextFill::Kind::Gradient ? *f : std::nullopt; };
    add(s("letterGradient"), [=]() -> QVariant { const auto f = gradient(); return f ? QVariant(toMap(f->gradient)) : QVariant(); }, [=](const QVariant &v) {
        auto f = gradient();
        if (!f) return;
        change(f->gradient, v.toMap());
        t.style(QStringLiteral("Text gradient"), [f](TextStyle &x) { x.character.fill = f; }, false);
    });
    add(s("gradientAcross"), [=]() -> QVariant { const auto f = gradient(); return f && f->acrossSlide; }, [=](const QVariant &v) { auto f = gradient(); if (!f) return; f->acrossSlide = v.toBool(); t.style(QStringLiteral("Text gradient"), [f](TextStyle &x) { x.character.fill = f; }, false); });

    // Paragraphs
    add(s("align"), [=] { return shown(shared([](const TextStyle &x) { return x.paragraph.alignment == E::Alignment::Natural ? E::Alignment::Left : x.paragraph.alignment; })); }, style("Alignment", true, [](TextStyle &x, const QVariant &v) { x.paragraph.alignment = E::Alignment(v.toInt()); }));
    add(s("valign"), [t] { return shown(common(t.boxes(), [](const E &x) { return x.verticalAlignment(); })); }, [t](const QVariant &v) { t.change(QStringLiteral("Vertical alignment"), [v](E &x) { x.setVerticalAlignment(E::VerticalAlignment(v.toInt())); }); });
    add(s("lineHeight"), [=] { return shown(shared([](const TextStyle &x) { return x.paragraph.lineHeightMultiple == 0 ? 1.0 : x.paragraph.lineHeightMultiple; })); }, style("Line height", true, [](TextStyle &x, const QVariant &v) { x.paragraph.lineHeightMultiple = v.toDouble(); }));
    add(s("lineGap"), [=] { return shown(shared([](const TextStyle &x) { return x.paragraph.lineSpacing; })); }, style("Line gap", true, [](TextStyle &x, const QVariant &v) { x.paragraph.lineSpacing = v.toDouble(); }));
    add(s("kern"), [=] { return shown(shared([](const TextStyle &x) { return x.character.kern; })); }, style("Letter spacing", false, [](TextStyle &x, const QVariant &v) { x.character.kern = v.toDouble(); }));
    add(s("paragraphGap"), [=] { return shown(shared([](const TextStyle &x) { return x.paragraph.spacing; })); }, style("Paragraph spacing", true, [](TextStyle &x, const QVariant &v) { x.paragraph.spacing = v.toDouble(); }));

    // Outline and shadow of the letters
    add(s("letterOutline"), [t] { const auto l = t.styles(); return std::any_of(l.begin(), l.end(), [](const TextStyle &x) { return x.character.strokeWidth != 0; }); }, style("Letter outline", false, [](TextStyle &x, const QVariant &v) { x.character.strokeWidth = v.toBool() ? -3 : 0; if (v.toBool() && !x.character.strokeColor) x.character.strokeColor = ProColor::black(); }));
    add(s("letterOutlineColor"), [=] { return shown(shared([](const TextStyle &x) { return x.character.strokeColor.value_or(ProColor::black()); })); }, style("Outline colour", false, [](TextStyle &x, const QVariant &v) { x.character.strokeColor = colorFrom(v); }));
    add(s("letterOutlineWidth"), [=] { return shown(shared([](const TextStyle &x) { return qAbs(x.character.strokeWidth); })); }, style("Outline thickness", false, [](TextStyle &x, const QVariant &v) { x.character.strokeWidth = x.character.strokeWidth > 0 ? v.toDouble() : -v.toDouble(); }));
    add(s("letterOutlineOnly"), [=]() -> QVariant { return shared([](const TextStyle &x) { return x.character.strokeWidth; }).value_or(0) > 0; }, style("Outline only", false, [](TextStyle &x, const QVariant &v) { const double w = x.character.strokeWidth == 0 ? 3 : qAbs(x.character.strokeWidth); x.character.strokeWidth = v.toBool() ? w : -w; }));
    add(s("textShadowOn"), [t] { return common(t.boxes(), [](const E &x) { return x.textShadowEnabled(); }).value_or(!t.boxes().isEmpty()); }, [t](const QVariant &v) { t.change(QStringLiteral("Text shadow"), [v](E &x) { if (v.toBool() && x.textShadow().opacity == 0) x.setTextShadow(ProShadow()); x.setTextShadowEnabled(v.toBool()); }); });
    add(s("textShadow"), [t]() -> QVariant { const auto l = t.boxes(); return toMap(l.isEmpty() ? ProShadow() : l.first().textShadow()); }, [t](const QVariant &v) {
        const auto l = t.boxes();
        ProShadow now = l.isEmpty() ? ProShadow() : l.first().textShadow();
        change(now, v.toMap());
        t.change(QStringLiteral("Text shadow"), [now](E &x) { x.setTextShadow(now); });
    });
}

} // namespace amvon::editor
