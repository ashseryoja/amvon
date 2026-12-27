#include "DateWords.h"
#include <QRegularExpression>

namespace amvon {

namespace {
const QLocale english{QLocale::English, QLocale::UnitedStates};
QString two(int n) { return QStringLiteral("%1").arg(n, 2, 10, QLatin1Char('0')); }
}
DateWords DateWords::of(const QLocale &l)
{
    DateWords w;
    const auto f = l.dateFormat(QLocale::ShortFormat);
    const auto d = f.indexOf(u'd'), m = f.indexOf(u'M'), y = f.indexOf(u'y');
    w.order = y >= 0 && y < d && y < m ? Order::YearFirst : m >= 0 && m < d ? Order::MonthFirst : Order::DayFirst;
    for (const auto c : f) if (QStringView(u"./-").contains(c)) { w.between = c; break; }
    w.is24 = !l.timeFormat(QLocale::ShortFormat).contains(u'a', Qt::CaseInsensitive);
    w.firstDay = int(l.firstDayOfWeek()) % 7 + 1;
    return w;
}
QString DateWords::weekday(int day, bool isShort) { return english.dayName((day + 5) % 7 + 1, isShort ? QLocale::ShortFormat : QLocale::LongFormat); }
QString DateWords::time(const QTime &t) const
{
    const auto end = t.second() ? QStringLiteral(":ss") : QString();
    return english.toString(t, is24 ? QStringLiteral("HH:mm") + end : QStringLiteral("h:mm") + end + QStringLiteral(" AP"));
}
QString DateWords::day(const QDate &d) const { return english.toString(d, order == Order::MonthFirst ? QStringLiteral("MMM d, yyyy") : QStringLiteral("d MMM yyyy")); }
QString DateWords::coming(const QDateTime &t, const QDate &today) const
{
    const auto away = today.daysTo(t.date());
    return (away == 0 ? QStringLiteral("Today") : away == 1 ? QStringLiteral("Tomorrow") : english.toString(t.date(), order == Order::MonthFirst ? QStringLiteral("ddd, MMM d") : QStringLiteral("ddd, d MMM"))) + QStringLiteral(", ") + time(QTime(t.time().hour(), t.time().minute()));
}

QList<DateWords::Part> DateWords::parts(bool showsDay) const
{
    QList<Part> l;
    if (showsDay) l = order == Order::DayFirst ? QList{Part::Day, Part::Month, Part::Year} : order == Order::MonthFirst ? QList{Part::Month, Part::Day, Part::Year} : QList{Part::Year, Part::Month, Part::Day};
    l += {Part::Hour, Part::Minute, Part::Second};
    if (!is24) l.append(Part::Half);
    return l;
}
QString DateWords::write(const QDateTime &t, bool showsDay) const
{
    QString s;
    const auto list = parts(showsDay);
    for (qsizetype i = 0; i < list.size(); ++i) {
        const auto p = list[i];
        if (i) s += p == Part::Hour || p == Part::Half ? u' ' : p == Part::Minute || p == Part::Second ? u':' : between;
        const int h = t.time().hour();
        s += p == Part::Day ? two(t.date().day()) : p == Part::Month ? two(t.date().month()) : p == Part::Year ? QStringLiteral("%1").arg(t.date().year(), 4, 10, QLatin1Char('0'))
           : p == Part::Hour ? two(is24 ? h : (h + 11) % 12 + 1) : p == Part::Minute ? two(t.time().minute()) : p == Part::Second ? two(t.time().second()) : h < 12 ? QStringLiteral("AM") : QStringLiteral("PM");
    }
    return s;
}
std::optional<QDateTime> DateWords::read(const QString &text, const QDateTime &base, bool showsDay) const
{
    static const QRegularExpression number(QStringLiteral("\\d+")), half(QStringLiteral("([ap])\\.?m"), QRegularExpression::CaseInsensitiveOption);
    QList<int> n;
    for (auto i = number.globalMatch(text); i.hasNext();) { const auto s = i.next().captured(); if (s.size() > 4) return std::nullopt; n.append(s.toInt()); }
    const auto list = parts(showsDay);
    const int days = showsDay ? 3 : 0;
    if (n.isEmpty() || n.size() < days || n.size() > days + 3) return std::nullopt;
    int y = base.date().year(), mo = base.date().month(), d = base.date().day();
    for (int i = 0; i < days; ++i) (list[i] == Part::Day ? d : list[i] == Part::Month ? mo : y) = n[i];
    if (showsDay && y < 100) y += 2000;
    QTime time = base.time();
    if (n.size() > days) {
        int h = n[days];
        if (const auto m = half.match(text); m.hasMatch()) { if (h < 1 || h > 12) return std::nullopt; h = h % 12 + (m.captured(1).toLower() == u"p" ? 12 : 0); }
        time = QTime(h, n.value(days + 1), n.value(days + 2));
    }
    const QDate date(y, mo, d);
    if (!time.isValid() || !date.isValid() || y < 1970 || y > 9000) return std::nullopt;
    return QDateTime(date, time, base.timeZone());
}
DateWords::Step DateWords::step(const QDateTime &t, bool showsDay, int cursor, int by) const
{
    const auto list = parts(showsDay);
    const auto spans = [&](const QString &s) {
        static const QRegularExpression word(QStringLiteral("[0-9A-Z]+"));
        QList<std::pair<int, int>> l;
        for (auto i = word.globalMatch(s); i.hasNext();) { const auto m = i.next(); l.append({int(m.capturedStart()), int(m.capturedLength())}); }
        return l;
    };
    int at = 0;
    const auto before = spans(write(t, showsDay));
    for (int i = 0; i < before.size(); ++i) if (before[i].first <= cursor) at = i;
    auto date = t.date();
    auto time = t.time();
    const auto turn = [&](int v, int of) { return ((v + by) % of + of) % of; };
    switch (list.value(at, Part::Hour)) {
    case Part::Day: date = date.addDays(by); break;
    case Part::Month: date = date.addMonths(by); break;
    case Part::Year: date = date.addYears(by); break;
    case Part::Hour: time.setHMS(turn(time.hour(), 24), time.minute(), time.second()); break;
    case Part::Minute: time.setHMS(time.hour(), turn(time.minute(), 60), time.second()); break;
    case Part::Second: time.setHMS(time.hour(), time.minute(), turn(time.second(), 60)); break;
    case Part::Half: time.setHMS((time.hour() + 12) % 24, time.minute(), time.second()); break;
    }
    const QDateTime next(date, time, t.timeZone());
    const auto after = spans(write(next, showsDay));
    return {next, after.value(at).first, after.value(at).second};
}

} // namespace amvon
