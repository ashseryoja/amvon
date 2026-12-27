#include "LiveValues.h"

namespace amvon {

// First version: completed by the owner of the outputs from LiveValues.swift, Builds.swift and StageCompositor.swift.
std::optional<RichText> LiveValues::text(const ProElement &e, const ProSlide *) const
{
    const auto l = e.raw.has(6) ? textLink(e) : std::nullopt;
    const auto s = l ? string(*l) : std::nullopt;
    return s ? std::optional(RichText(*s, RichText::baseStyle(e))) : std::nullopt;
}
std::optional<QString> LiveValues::string(const WireMessage &link) const
{
    if (const auto t = link.message(3)) if (const auto *timer = ProReference{t->message(1).value_or(WireMessage()).string(1).value_or(QString()), t->string(2).value_or(QString())}.find(context->workspace()->timers.items())) return context->live()->timerText().value(timer->id);
    return std::nullopt;
}
ProSlide LiveValues::withTimers(const ProSlide &s) const
{
    ProSlide o = s;
    auto list = s.elements();
    for (auto &e : list) if (const auto t = text(e)) t->store(e);
    o.setElements(list);
    return o;
}
bool LiveValues::showsTenths(const ProSlide &) { return false; }
bool LiveValues::isVisible(const ProElement &e, const ProSlide *) const { return !e.isHidden(); }
QStringList LiveValues::signature(const ProSlide &s) const { QStringList o; for (const auto &e : s.elements()) if (e.raw.has(6)) o.append(string(textLink(e).value_or(WireMessage())).value_or(QString())); return o; }
QString LiveValues::duration(double s)
{
    const auto n = qint64(std::floor(qAbs(s)));
    const QString t = n >= 3600 ? QStringLiteral("%1:%2:%3").arg(n / 3600).arg(n / 60 % 60, 2, 10, QLatin1Char('0')).arg(n % 60, 2, 10, QLatin1Char('0')) : QStringLiteral("%1:%2").arg(n / 60).arg(n % 60, 2, 10, QLatin1Char('0'));
    return s < 0 && n ? u'-' + t : t;
}
QString LiveValues::words(const ProSlide &s) { QStringList o; for (const auto &e : wordBoxes(s)) if (const auto t = RichText::plain(e); !t.isEmpty()) o.append(t); return o.join(u'\n'); }
BuildSchedule::BuildSchedule(const ProSlide &) {}
bool BuildSchedule::has(const QString &e) const { for (const auto &x : events) if (x.element == e) return true; return false; }
bool BuildSchedule::isShown(const QString &, int) const { return true; }
namespace builds {
bool advance(LiveState *) { return false; }
bool advanceAnnouncement(LiveState *) { return false; }
std::optional<Transition> ownTransition(const ProSlide &s) { return transition(s); }
}
StageValues::Value StageValues::value(const StageLayoutSpec::Content &) const { return context ? Value() : Value(); }
StageLayoutSpec StageValues::layout(const QUuid &, const Workspace &ws) { return ws.stageLayouts.items().isEmpty() ? StageLayoutSpec() : ws.stageLayouts.items().first(); }
QList<StageLayoutSpec> StageValues::builtIn() { return {}; }

} // namespace amvon
