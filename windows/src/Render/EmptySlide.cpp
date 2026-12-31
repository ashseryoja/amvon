#include "EmptySlide.h"
#include "ElementStyle.h"
#include "Fontbook.h"
#include "RichText.h"
#include <cmath>

namespace amvon {

QString newTextFont()
{
    static const QString name = fontbook::isInstalled(QStringLiteral("HelveticaNeue")) ? QStringLiteral("HelveticaNeue") : QStringLiteral("ArialMT");
    return name;
}
ProElement makeText(const QString &words, const ProRect &frame, const QString &name, double size)
{
    ProElement e(name, frame, QByteArray());
    e.raw.setInt(4, 2);
    TextStyle s;
    s.character.font = newTextFont();
    s.character.size = size;
    s.paragraph.alignment = ProElement::Alignment::Center;
    RichText(words, s).store(e, s);
    e.raw.edit({1, 13}, [](WireMessage &t) { t.edit({4}, [](WireMessage &m) { m.setReal(2, 315); m.setReal(3, 5); m.setReal(4, 5); m.setMessage(5, ProColor::black().raw()); m.setReal(6, 0.75); }); });
    setScroller(e, ProScroller());
    e.raw.edit({9}, [](WireMessage &m) { m.remove(1); });
    return e;
}
ProElement emptied(const ProElement &from)
{
    ProElement e = from;
    RichText().store(e, RichText::baseStyle(from));
    return e;
}
ProSlide emptySlide(const std::optional<ProSlide> &beside, const ProSize &size)
{
    ProSlide s = beside ? *beside : ProSlide(size);
    if (s.notesRTF()) s.setNotesRTF(std::nullopt);
    if (transition(s)) setTransition(s, std::nullopt);
    QList<ProElement> boxes;
    for (const auto &e : s.elements()) if (isTextBox(e)) boxes.append(emptied(e));
    if (boxes.isEmpty()) {
        const auto z = s.size();
        boxes.append(makeText(QString(), {std::round(z.width * 0.06), std::round(z.height * 0.1), std::round(z.width * 0.88), std::round(z.height * 0.8)}, QStringLiteral("Text"), std::round(z.height * 80 / 1080)));
    }
    s.setElements(boxes);
    return s;
}

} // namespace amvon
