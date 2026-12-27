#pragma once
#include "Core/Models.h"
#include "ElementStyle.h"
#include <QFont>
#include <QMap>
#include <memory>

// Text with styles, as it is kept in a slide: RTF for what RTF can hold, and fields beside it for the rest.
// The same rules as `RichText` in Sources/Render/Text.swift; positions and lengths are in UTF-16 units there and here.

namespace amvon {

struct TextFill {
    enum class Kind { Gradient, CutOut, Media, Other };
    Kind kind = Kind::Gradient;
    ProGradient gradient;
    /// Stretches the gradient over the whole slide instead of the text.
    bool acrossSlide = false;
    QByteArray data;           ///< encoded picture, or an encoded effect this app keeps but does not draw
    bool operator==(const TextFill &) const = default;
};
struct CharStyle {
    /// PostScript name of the font as the file has it ("HelveticaNeue-Bold"), installed or not. `Fonts::font` finds what to draw it with.
    QString font = QStringLiteral("HelveticaNeue");
    double size = 80;
    ProColor color = ProColor::white();
    double kern = 0, baseline = 0;
    /// Percent of the size; negative strokes and fills, as on the Mac.
    double strokeWidth = 0;
    std::optional<ProColor> strokeColor, background, underlineColor, strikeColor;
    /// NSUnderlineStyle: 1 single, 2 thick, 9 double; bits 8…10 the pattern; 0x8000 by word.
    int underline = 0, strike = 0, superscript = 0;
    ProElement::Capitalization caps = ProElement::Capitalization::None;
    /// Without it the text has `color`.
    std::optional<TextFill> fill;
    /// Other stored range attributes, kept as they are: encoded value by field number.
    QMap<int, QByteArray> custom;
    /// Slant and stretch that RTF can hold beside the font; 0 leaves letters as they are.
    double obliqueness = 0, expansion = 0;
    /// Letters such as "fi" may join.
    bool ligatures = true;
    bool operator==(const CharStyle &) const = default;
};
struct ListStyle {
    /// As in RTF: "{disc}", "{decimal}."
    QString format = QStringLiteral("{disc}");
    int start = 1;
    bool operator==(const ListStyle &) const = default;
};
struct ParagraphStyle {
    ProElement::Alignment alignment = ProElement::Alignment::Natural;
    double firstIndent = 0, headIndent = 0, tailIndent = 0;
    double lineHeightMultiple = 0, minLineHeight = 0, maxLineHeight = 0, lineSpacing = 0, spacing = 0, spacingBefore = 0;
    /// `alignment`: 0 left, 1 right, 2 centre, 3 at the decimal point.
    struct Tab { double position = 0; int alignment = 0; bool operator==(const Tab &) const = default; };
    /// Empty: one every 28 points, as text on the Mac has them.
    QList<Tab> tabs;
    double tabInterval = 0;
    std::optional<ListStyle> list;
    /// 0 by the letters, 1 left to right, 2 right to left.
    int direction = 0;
    bool operator==(const ParagraphStyle &) const = default;
};
struct TextStyle {
    CharStyle character;
    ParagraphStyle paragraph;
    bool operator==(const TextStyle &) const = default;
};

/// A plain value: copy it, change it, store it.
class RichText {
public:
    struct Run { int length = 0; TextStyle style; bool operator==(const Run &) const = default; };
    QString text;
    /// Together exactly as long as `text`.
    QList<Run> runs;

    RichText() = default;
    RichText(const QString &t, const TextStyle &s) : text(t) { if (!t.isEmpty()) runs.append({int(t.size()), s}); }
    int length() const { return int(text.size()); }
    bool isEmpty() const { return text.isEmpty(); }
    bool operator==(const RichText &) const = default;

    // Editing
    /// The style at a position; at the end the one of the last letter.
    TextStyle styleAt(int position) const;
    RichText mid(int from, int length = -1) const;
    void replace(int from, int length, const RichText &with);
    /// New letters take the style in front of them, or the one behind at the start.
    void replace(int from, int length, const QString &with);
    void append(const RichText &t) { replace(this->length(), 0, t); }
    /// Changes the styles of a range.
    void apply(int from, int length, const std::function<void(TextStyle &)> &change);
    /// Calls `f(from, length, style)` for every stretch of one style in a range.
    void each(int from, int length, const std::function<void(int, int, const TextStyle &)> &f) const;
    /// Starts and lengths of paragraphs, line break included.
    QList<std::pair<int, int>> paragraphs() const;
    RichText scaled(double k) const;
    /// The size of the biggest letters.
    double biggest() const;

    // Files
    /// The text as stored, without styles kept outside the RTF. List markers are not part of the text; `display` adds them. Cached.
    static RichText parse(const QByteArray &rtf);
    QByteArray rtf() const;
    static QString plain(const ProElement &e);
    /// The stored text with capitals, gradients and other range styles attached.
    static RichText styled(const ProElement &e);
    static std::optional<TextFill> wholeFill(const ProElement &e);
    /// How text typed into an empty box looks.
    static TextStyle baseStyle(const ProElement &e);
    /// Puts text into an object: the RTF, the stored attributes that describe it, and range styles, all in agreement.
    /// An empty text keeps the object's style, or takes `emptyStyle`.
    void store(ProElement &e, const std::optional<TextStyle> &emptyStyle = std::nullopt) const;
    /// Text as it appears on screen: capitals, line transform, list markers. Stored text is never changed by any of them.
    static RichText display(const ProElement &e, const RichText *override = nullptr);
    /// Marker formats with the numbers files use for them.
    static const QList<std::pair<QString, int>> &listFormats();
    /// What stands in front of a paragraph of a list: marker(3) of "{decimal}." is "3.".
    static QString marker(const ListStyle &l, int number);
};

/// Fonts by the names files use, on every system.
namespace fontbook {
/// What a font is drawn with here, at a size in pixels. A font that is not installed gets one of the same kind.
QFont font(const QString &postScriptName, double size);
bool isInstalled(const QString &postScriptName);
/// Installed families, and the faces of one: {title: "Bold Italic", name: "Arial-BoldItalicMT"}.
QStringList families();
struct Face { QString title, name; };
QList<Face> faces(const QString &family);
QString familyOf(const QString &postScriptName);
/// The name of the face within its family: "Bold Italic". Empty when nothing is known about the font.
QString styleOf(const QString &postScriptName);
/// The PostScript name for any name of a font: "Arial" → "ArialMT", "Arial Bold" → "Arial-BoldMT". A name nobody knows comes back as it is.
QString postScriptName(const QString &anyName);
/// The same font with other traits, where it has such a face.
QString withTraits(const QString &postScriptName, bool bold, bool italic);
bool isBold(const QString &postScriptName);
bool isItalic(const QString &postScriptName);
}

/// Where the words of an object end up. The renderer and the editor's text field share it, so typing happens in place.
class TextLayout {
public:
    explicit TextLayout(const ProElement &e, const RichText *override = nullptr);
    /// Plain text in a box of a width, for measuring and for our own lists.
    TextLayout(const RichText &t, double width);
    /// Text as drawn, after capitals, transforms and scaling.
    RichText text;
    /// The object's box; taller than stored when it grows with its text.
    QRectF frame;
    /// The box without its margins.
    QRectF area;
    double height = 0, top = 0;
    /// What the box's scaling mode did to the stored sizes.
    double scale = 1;

    struct Line { int from = 0, length = 0; QRectF rect; double baseline = 0; };
    /// All lines, with the space their words take, in slide coordinates, empty ones too.
    QList<Line> lines() const;
    /// Around the words of all lines.
    QRectF wordsRect() const;
    /// Draws letters, underlines and backgrounds in slide coordinates. `white` draws a stencil of the letters.
    void draw(QPainter *p, bool white = false) const;
    /// Letters with a fill of their own, in white, as a stencil for it.
    void drawStencil(QPainter *p, const TextFill &fill) const;
    /// Everything but what the stencils show: other letters, and the outlines and backgrounds of all.
    void drawRest(QPainter *p) const;
    // For typing in place
    int positionAt(const QPointF &p) const;
    QRectF cursorAt(int position) const;
    QList<QRectF> selection(int from, int length) const;

    /// How much sizes are multiplied so that the text fits. `atLeast`: the text gets no smaller than this, even if it does not fit then.
    static double fitScale(const RichText &t, const QSizeF &size, ProElement::Scaling mode, double atLeast = 0);
    static double height_(const RichText &t, double width);
    /// True when the text does not fit its box and will be cut off.
    static bool overflows(const ProElement &e);
private:
    struct Laid;
    enum class Pass { All, White, Stencil, Rest };
    std::shared_ptr<const Laid> laid;
    void paint(QPainter *p, Pass pass, const TextFill *only) const;
};

/// How big the words of a box are: one size, or as big as the box allows, between two limits that may both be left open.
/// In the file this is ProPresenter's own scaling: the stored size is the biggest one (text down), the smallest one (text up) or only a hint (up and down).
/// It knows one limit at a time, so with two the smallest is kept beside them, see `ProElement::smallestText`.
struct TextFit {
    bool fills = false;
    double size = 80;                          ///< when it is fixed
    std::optional<double> smallest, largest;
    /// All letters have one size. Otherwise they keep their proportions, and the sizes here are those of the biggest ones.
    bool isEven = true;
    TextFit() = default;
    explicit TextFit(const ProElement &e);
    /// Boxes of stage layouts keep the same in fields of their own.
    explicit TextFit(const StageLayoutSpec::Box &b);
    /// The smallest the letters can get. Nothing: as small as they have to be.
    std::optional<double> least() const { return fills ? smallest : std::optional<double>(size); }
    /// Limits never cross: the one just changed pushes the other.
    void setSmallest(std::optional<double> v) { smallest = v; if (v && largest && *largest < *v) largest = v; }
    void setLargest(std::optional<double> v) { largest = v; if (v && smallest && *smallest > *v) smallest = v; }
    void put(ProElement &e) const;
    void put(StageLayoutSpec::Box &b) const;
    static void edit(ProElement &e, const std::function<void(TextFit &)> &change);
    /// How big the biggest letters are now.
    static double shown(const ProElement &e);
    bool operator==(const TextFit &) const = default;
};

} // namespace amvon
