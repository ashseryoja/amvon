#include "RichText.h"
#include <QMutex>
#include <QPainter>
#include <QTextLayout>
#include <QFontDatabase>
#include <QFontInfo>

namespace amvon {

// First version: Render's owner completes it (line heights, lists, tabs, fills, backgrounds) and measures it against the Mac app.
struct TextLayout::Paragraph {
    int from = 0, length = 0;
    double y = 0, height = 0;
    QTextLayout layout;
};
static QList<QTextLayout::FormatRange> formats(const RichText &t, int from, int length, bool white)
{
    QList<QTextLayout::FormatRange> out;
    t.each(from, length, [&](int a, int n, const TextStyle &s) {
        QTextCharFormat f;
        auto font = fontbook::font(s.character.font, s.character.size);
        if (s.character.kern != 0) font.setLetterSpacing(QFont::AbsoluteSpacing, s.character.kern);
        f.setFont(font);
        f.setForeground(white ? QColor(Qt::white) : s.character.color.color());
        if (s.character.underline) f.setFontUnderline(true);
        if (s.character.strike) f.setFontStrikeOut(true);
        out.append({a - from, n, f});
    });
    return out;
}
TextLayout::TextLayout(const RichText &t, double width) : text(t), frame(0, 0, width, 0), area(frame) { build(width); }
TextLayout::TextLayout(const ProElement &e, const RichText *override)
{
    frame = QRectF(e.frame().x, e.frame().y, qMax(0.0, e.frame().width), qMax(0.0, e.frame().height));
    const auto m = margins(e);
    const auto inner = [&] { return QRectF(frame.x() + m.left, frame.y() + m.top, qMax(1.0, frame.width() - m.left - m.right), qMax(1.0, frame.height() - m.top - m.bottom)); };
    area = inner();
    const auto shown = RichText::display(e, override);
    scale = fitScale(shown, area.size(), e.textScaling(), e.smallestText() ? *e.smallestText() / shown.biggest() : 0);
    text = shown.scaled(scale);
    build(area.width());
    if (e.textScaling() == ProElement::Scaling::Container) { frame.setHeight(qMax(frame.height(), height + m.top + m.bottom)); area.setHeight(qMax(1.0, frame.height() - m.top - m.bottom)); }
    top = e.verticalAlignment() == ProElement::VerticalAlignment::Top ? area.top() : e.verticalAlignment() == ProElement::VerticalAlignment::Middle ? area.center().y() - height / 2 : area.bottom() - height;
}
void TextLayout::build(double width)
{
    paragraphs.clear();
    height = 0;
    auto all = text.paragraphs();
    if (text.text.endsWith(u'\n')) all.append({text.length(), 0});
    for (const auto &[from, length] : all) {
        auto p = std::make_shared<Paragraph>();
        p->from = from; p->length = length;
        const auto words = text.text.mid(from, length);
        p->layout.setText(words.endsWith(u'\n') ? words.chopped(1) : words);
        const auto style = text.styleAt(from);
        p->layout.setFont(fontbook::font(style.character.font, style.character.size));
        p->layout.setFormats(formats(text, from, int(p->layout.text().size()), false));
        QTextOption o;
        const auto a = style.paragraph.alignment;
        o.setAlignment(a == ProElement::Alignment::Center ? Qt::AlignHCenter : a == ProElement::Alignment::Right ? Qt::AlignRight : a == ProElement::Alignment::Justified ? Qt::AlignJustify : Qt::AlignLeft);
        o.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        p->layout.setTextOption(o);
        p->layout.beginLayout();
        double y = 0;
        for (;;) { auto l = p->layout.createLine(); if (!l.isValid()) break; l.setLineWidth(width); l.setLeadingIncluded(true); l.setPosition({0, y}); y += l.height(); }
        p->layout.endLayout();
        p->y = height; p->height = y;
        height += y;
        paragraphs.append(p);
    }
}
double TextLayout::height_(const RichText &t, double width) { return t.isEmpty() ? 0 : TextLayout(t, width).height; }
QList<TextLayout::Line> TextLayout::lines() const
{
    QList<Line> out;
    for (const auto &p : paragraphs) for (int i = 0; i < p->layout.lineCount(); ++i) { const auto l = p->layout.lineAt(i); out.append({p->from + l.textStart(), l.textLength(), l.naturalTextRect().translated(area.x(), top + p->y), top + p->y + l.y() + l.ascent()}); }
    return out;
}
void TextLayout::draw(QPainter *painter, bool white) const
{
    for (const auto &p : paragraphs) {
        if (white) { QTextLayout::FormatRange all; all.start = 0; all.length = int(p->layout.text().size()); all.format.setForeground(Qt::white); p->layout.draw(painter, {area.x(), top + p->y}, {all}); }
        else p->layout.draw(painter, {area.x(), top + p->y});
    }
}
int TextLayout::positionAt(const QPointF &at) const
{
    const QPointF q(at.x() - area.x(), at.y() - top);
    for (const auto &p : paragraphs) if (q.y() < p->y + p->height || p == paragraphs.last())
        for (int i = 0; i < p->layout.lineCount(); ++i) { const auto l = p->layout.lineAt(i); if (q.y() - p->y < l.y() + l.height() || i == p->layout.lineCount() - 1) return p->from + l.xToCursor(q.x()); }
    return 0;
}
QRectF TextLayout::cursorAt(int position) const
{
    for (const auto &p : paragraphs) if (position <= p->from + p->layout.text().size() || p == paragraphs.last()) {
        const int at = qBound(0, position - p->from, int(p->layout.text().size()));
        const auto l = p->layout.lineForTextPosition(at);
        if (l.isValid()) return QRectF(area.x() + l.cursorToX(at), top + p->y + l.y(), 0, l.height());
    }
    return QRectF(area.center().x(), top, 0, 20);
}
QList<QRectF> TextLayout::selection(int from, int length) const
{
    QList<QRectF> out;
    for (const auto &p : paragraphs) for (int i = 0; i < p->layout.lineCount(); ++i) {
        const auto l = p->layout.lineAt(i);
        const int a = qMax(from, p->from + l.textStart()) - p->from, b = qMin(from + length, p->from + l.textStart() + l.textLength()) - p->from;
        if (b > a) { const double x = l.cursorToX(a), y = l.cursorToX(b); out.append(QRectF(area.x() + qMin(x, y), top + p->y + l.y(), qAbs(y - x), l.height())); }
    }
    return out;
}
double TextLayout::fitScale(const RichText &t, const QSizeF &size, ProElement::Scaling mode, double atLeast)
{
    using S = ProElement::Scaling;
    if (t.isEmpty() || size.width() <= 1 || size.height() <= 1 || mode == S::None || mode == S::Container) return 1;
    const auto fits = [&](double k) {
        const TextLayout l(t.scaled(k), size.width());
        if (l.height > size.height()) return false;
        for (const auto &line : l.lines()) if (line.rect.width() > size.width() + 0.5) return false;
        return true;
    };
    double lo = 0.05, hi = 1;
    if (fits(1)) { if (mode == S::FontDown) return 1; lo = 1; hi = 2; while (hi < 40 && fits(hi)) { lo = hi; hi *= 2; } }
    else if (mode == S::FontUp || atLeast >= 1) return 1;
    else if (atLeast > lo) { if (!fits(atLeast)) return atLeast; lo = atLeast; }
    for (int i = 0; i < 10; ++i) { const double k = (lo + hi) / 2; if (fits(k)) lo = k; else hi = k; }
    return lo;
}
bool TextLayout::overflows(const ProElement &e)
{
    using S = ProElement::Scaling;
    const auto m = e.textScaling();
    if (!e.rtf() || !(m == S::None || m == S::FontUp || (m == S::FontDown && e.smallestText())) || scroller(e).isEnabled) return false;
    const TextLayout l(e);
    return l.height > l.area.height() + 1;
}

// MARK: Fonts
namespace fontbook {
QFont font(const QString &name, double size)
{
    static QHash<QString, QFont> known;
    static QMutex lock;
    QMutexLocker l(&lock);
    auto i = known.constFind(name);
    if (i == known.constEnd()) {
        const auto cut = name.indexOf(u'-');
        QString family = cut < 0 ? name : name.left(cut);
        const QString face = cut < 0 ? QString() : name.mid(cut + 1);
        const auto all = QFontDatabase::families();
        const auto key = [](QString s) { return s.remove(u' ').toLower(); };
        QString found;
        for (const auto &f : all) if (key(f) == key(family) || key(f) == key(family.chopped(family.endsWith(QStringLiteral("MT")) ? 2 : 0))) { found = f; break; }
        QFont f(found.isEmpty() ? QStringLiteral("Arial") : found);
        const auto low = face.toLower();
        if (low.contains(u"black") || low.contains(u"heavy")) f.setWeight(QFont::Black); else if (low.contains(u"semibold") || low.contains(u"demi")) f.setWeight(QFont::DemiBold); else if (low.contains(u"bold")) f.setWeight(QFont::Bold); else if (low.contains(u"medium")) f.setWeight(QFont::Medium); else if (low.contains(u"light")) f.setWeight(QFont::Light);
        f.setItalic(low.contains(u"italic") || low.contains(u"oblique"));
        i = known.insert(name, f);
    }
    QFont f = *i;
    f.setPixelSize(qMax(1, qRound(size)));
    f.setHintingPreference(QFont::PreferNoHinting);
    f.setStyleStrategy(QFont::PreferAntialias);
    return f;
}
bool isInstalled(const QString &name) { return QFontInfo(font(name, 20)).family().remove(u' ').startsWith(name.section(u'-', 0, 0).left(4), Qt::CaseInsensitive); }
QStringList families() { auto l = QFontDatabase::families(); l.removeIf([](const QString &f) { return f.startsWith(u'.') || f.startsWith(u'@'); }); return l; }
QList<Face> faces(const QString &family) { QList<Face> o; for (const auto &s : QFontDatabase::styles(family)) o.append({s, QString(family).remove(u' ') + (s == u"Regular" ? QString() : u'-' + QString(s).remove(u' '))}); return o; }
QString familyOf(const QString &name) { return font(name, 20).family(); }
QString withTraits(const QString &name, bool bold, bool italic) { return name.section(u'-', 0, 0) + (bold || italic ? QStringLiteral("-") : QString()) + (bold ? QStringLiteral("Bold") : QString()) + (italic ? QStringLiteral("Italic") : QString()); }
bool isBold(const QString &name) { return name.contains(QStringLiteral("Bold"), Qt::CaseInsensitive); }
bool isItalic(const QString &name) { return name.contains(QStringLiteral("Italic"), Qt::CaseInsensitive) || name.contains(QStringLiteral("Oblique"), Qt::CaseInsensitive); }
}

// MARK: Size
TextFit::TextFit(const ProElement &e) { size = RichText::baseStyle(e).character.size; }
void TextFit::put(ProElement &e) const { auto t = RichText::styled(e); t.apply(0, t.length(), [&](TextStyle &s) { s.character.size = size; }); t.store(e); }
void TextFit::edit(ProElement &e, const std::function<void(TextFit &)> &change) { TextFit f(e); const auto old = f; change(f); if (!(f == old)) f.put(e); }
double TextFit::shown(const ProElement &e) { const TextLayout l(e); return l.text.isEmpty() ? TextFit(e).size : l.text.biggest(); }

} // namespace amvon
