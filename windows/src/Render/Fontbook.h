#pragma once
#include "RichText.h"
#include <QByteArray>
#include <QHash>
#include <QRawFont>
#include <QStringList>
#include <memory>

// What `fontbook` knows beyond the names: the letters a font is really drawn with here, and its measures. For the text layout.
// Sizes are parts of the font's size.

namespace amvon::fontbook {

struct Drawn {
    /// The installed face, as people know it, and its PostScript name.
    QString family, style, name;
    /// The same as `QFontDatabase` finds it. Of a font with all weights in one file it may be any face: `coordinates` say the rest.
    QString face, faceStyle;
    int faceWeight = 400;
    int weight = 400;
    bool isItalic = false;
    /// The font itself is installed.
    bool isExact = false;
    /// How much a stand-in is widened, so that lines are as long as with the font the file asks for, and slanted when it has no italic face.
    double stretch = 1, slant = 0;
    /// Of the font asked for, as Core Text measures it: above the line, below it, and the gap to the next one.
    double ascent = 0.9, descent = 0.2, leading = 0;
    /// Where a font with all weights in one file is set: a number for each of its axes. Empty for others.
    QList<double> coordinates;
    /// The tags of the axes, in the same order.
    QList<quint32> axes;
    double underline = -0.1, underlineHeight = 0.05, strike = 0.25, strikeHeight = 0.05;
};
/// Safe on every thread, like everything here.
Drawn drawn(const QString &postScriptName);

/// The size of `design` and `raw`: big enough that nothing gets rounded.
inline constexpr int designSize = 1000;
QFont design(const QString &postScriptName);
/// Belongs to the calling thread.
QRawFont raw(const QString &postScriptName);
/// A table of its file.
QByteArray table(const QString &postScriptName, const char *tag);
/// The font itself, or another installed one that has a sign it lacks. `isPicture`: the sign asks for its coloured form.
QString fontFor(const QString &postScriptName, char32_t c, bool isPicture = false);

/// What a font with all weights in one file changes about the space between two letters, which Qt leaves out. In thousandths of the size.
class Kerning {
public:
    /// Nothing for ordinary fonts.
    static std::shared_ptr<const Kerning> of(const QString &postScriptName);
    double between(quint32 left, quint32 right) const;
private:
    struct Tables;
    std::shared_ptr<const Tables> tables;
};

/// The families of all installed fonts by their PostScript and full names, in small letters. Empty where the system has no such list at hand; then the files are opened.
QHash<QString, QStringList> systemPlaces();

/// Rises when fonts were installed or removed, for those who keep what they measured.
int generation();

} // namespace amvon::fontbook
