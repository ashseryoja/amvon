#pragma once
#include "Config.h"
#include "Render/RichText.h"

namespace amvon {

/// Makes and edits the slides behind props.
namespace propArt {
enum class Shape { Rectangle, Ellipse, Rounded };
inline constexpr Shape allShapes[] = {Shape::Rectangle, Shape::Ellipse, Shape::Rounded};
QString title(Shape s);
QString symbol(Shape s);

/// The size of the first audience screen.
ProSize canvas(const Workspace &ws);
ProSlide slide(const QByteArray &data);
ProSlide text(const QString &words, const ProSize &size);
ProSlide shape(Shape s, const ProSize &size);
/// The picture keeps its proportions, at most a third of the screen, in the lower right corner where logos usually go.
std::optional<ProSlide> image(const QString &path, const ProSize &size);
/// Everything on a slide except its background and notes.
ProSlide copy(const ProSlide &s, bool withBackground);

std::optional<Shape> shapeOf(const ProElement &e);
void setShape(ProElement &e, Shape s);
/// 0…2 from the left and from the top.
struct Spot { int x = 1, y = 1; };
QString title(Spot s);
ProRect placed(const ProRect &f, Spot s, const ProSize &size);

/// How the words of an object look: one style for all of them.
TextStyle style(const ProElement &e);
/// New words in the look of the old ones.
void setText(ProElement &e, const QString &words);
void restyle(ProElement &e, const std::function<void(TextStyle &)> &change);
void setFamily(ProElement &e, const QString &family);
void setBold(ProElement &e, bool bold);
void setSize(ProElement &e, double size);
void setColor(ProElement &e, const ProColor &c);
void setAlignment(ProElement &e, ProElement::Alignment a);

/// Live text.
struct Link {
    enum class Kind { None, Clock, Timer, Other };
    Kind kind = Kind::None;
    QUuid timer;
    bool operator==(const Link &) const = default;
};
Link link(const ProElement &e, const QList<TimerSpec> &timers);
void setLink(ProElement &e, const Link &l, const QList<TimerSpec> &timers);
bool showsClock(const ProSlide &s);
}

/// The digits on the slide of the look are an ordinary text whose timer has no name yet; showing a timer fills it in.
namespace timerArt {
inline const QString sample = QStringLiteral("5:00");
/// Large white digits in the middle.
ProSlide standard(const ProSize &size);
ProSlide slide(const TimerLook &look, const ProSize &size);
bool isTimer(const ProElement &e);
/// The look with the digits of one timer.
ProSlide slide(const TimerLook &look, const TimerSpec &t, const ProSize &size);
/// The look with some digits to see while it is edited.
ProSlide shown(const ProSlide &s, const QString &digits);
/// After the slide editor: something must still show the time.
ProSlide repaired(const ProSlide &s);
}

} // namespace amvon
