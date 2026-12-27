#pragma once
#include "Render/SlideRenderer.h"

// Changes to the style of letters shared by the inspector, the keyboard and the quick style popover.

namespace amvon::editor {

using Styling = std::function<void(TextStyle &)>;

namespace letters {
/// Name of the family as the file knows it, also when it is not installed here.
QString family(const TextStyle &s);
/// Another family in the face nearest to the one there is now.
void setFamily(TextStyle &s, const QString &family);
void setSize(TextStyle &s, double size);
void setBold(TextStyle &s, bool on);
void setItalic(TextStyle &s, bool on);
inline bool isBold(const TextStyle &s) { return fontbook::isBold(s.character.font); }
inline bool isItalic(const TextStyle &s) { return fontbook::isItalic(s.character.font); }
/// Nothing: no list.
void setList(TextStyle &s, const std::optional<QString> &format, int start = 1);
/// "{decimal}." in its parts: which of `RichText::listFormats`, what stands before and after. −1: not one of them.
struct Marker { int kind = -1; QString before, after; };
Marker marker(const ListStyle &l);
QString format(const Marker &m);
/// "•", "3.", "iv)" for the n-th item, counted from 0.
QString markerText(const ListStyle &l, int item);
}

/// Changes the style of a whole box, also of an empty one.
void restyle(ProElement &e, const Styling &change);
/// Makes a growing box exactly as tall as its text.
void settle(ProElement &e);
/// The same text after someone typed in it: what changed takes the look of its neighbour, the rest keeps its own.
RichText retyped(const RichText &was, const QString &now, const TextStyle &empty);

/// Live sources a text can be linked to: exactly those `LiveValues` can fill in.
enum class LinkKind { SlideText, NextText, Notes, NextNotes, Element, Timer, Clock, VideoCountdown, AudioCountdown, Timecode, Group, Label, SlideCount, SlidesLeft, SlideTotal, Presentation, Credits, Recording };
namespace links {
QString title(LinkKind k);
/// Words shown on the canvas and in the file until the real value arrives.
QString sample(LinkKind k);
struct Section { QString title; QList<LinkKind> kinds; };
const QList<Section> &menu();
/// Nothing for sources this app keeps but cannot fill in.
std::optional<LinkKind> kind(const WireMessage &link);
std::optional<LinkKind> kind(const ProElement &e);
WireMessage make(LinkKind k, const std::optional<ProReference> &target = std::nullopt);
}

/// Changes to whole slides and presentations, apart from any view.
namespace slidetools {
/// A new canvas size. With `scaling` everything on the slide keeps its place and proportion.
void resize(ProSlide &s, const ProSize &size, bool scaling);
void eachSlide(ProPresentation &p, const std::function<void(ProSlide &)> &change);
/// Puts a theme slide's look on a slide and writes it as the slide's own.
ProSlide apply(const ProSlide &theme, const ProSlide &slide, bool background = true);
}

/// New objects as the Mac app and ProPresenter make them.
/// The font of a new text: Helvetica Neue as on the Mac, or Arial where that is not installed. Both computers have Arial.
QString newTextFont();
ProElement makeText(const QString &words, const ProRect &frame, const QString &name, double size = 42);
ProElement makeShape(const QString &name, const ProRect &frame);
/// Name for lists: its own, otherwise its first words or its kind.
QString titleOf(const ProElement &e);
QString symbolOf(const ProElement &e);

} // namespace amvon::editor
