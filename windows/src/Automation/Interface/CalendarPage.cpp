#include "CalendarPage.h"
#include "Core/System.h"
#include <algorithm>

namespace amvon {

using namespace Qt::StringLiterals;

CalendarPage::CalendarPage(QObject *parent) : QObject(parent), model(AutomationModel::instance())
{
    connect(&model->scheduler, &Scheduler::changed, this, &CalendarPage::update);
    connect(&model->scheduler.store, &StoreBase::changed, this, &CalendarPage::update);
    connect(&model->scheduler, &Scheduler::limitChanged, this, &CalendarPage::changed);
    midnight.setSingleShot(true);
    midnight.callOnTimeout(this, &CalendarPage::update);
    connect(SystemEvents::shared(), &SystemEvents::woke, this, &CalendarPage::update);
    if (const auto &l = model->scheduler.store.items(); !l.isEmpty()) selected = l.first().id.toString(QUuid::WithoutBraces);
    update();
}
void CalendarPage::update()
{
    const auto &s = model->scheduler;
    const double now = s.now();
    const auto zone = s.zone();
    QList<RowList::Row> next;
    for (const auto &e : s.store.items()) next.append({e.id.toString(QUuid::WithoutBraces), {title(e), words(e.when, dates), e.isOn, !e.command, e.command && e.isOn && !e.next(now, zone)}});
    rows.setRows(next);
    if (!opened() && !next.isEmpty()) selected = next.first().key;
    const auto today = QDateTime::currentDateTime();
    midnight.start(int(std::min<qint64>(today.msecsTo(today.date().addDays(1).startOfDay()) + 1000, 24 * 3600 * 1000)));
    emit changed();
}
QString CalendarPage::words(const ScheduledEvent::When &w, const DateWords &d)
{
    if (!w.isWeekly) return d.moment(w.once.date());
    QString which;
    if (w.days.size() == 7) which = u"Every day"_s;
    else if (w.days.empty()) which = u"No days chosen"_s;
    else if (w.days == std::set{2, 3, 4, 5, 6}) which = u"Weekdays"_s;
    else if (w.days.size() == 1) which = u"Every "_s + DateWords::weekday(*w.days.begin());
    else { QStringList l; for (const int x : w.days) l.append(DateWords::weekday(x, true)); which = l.join(u", "); }
    return which + u", "_s + d.time(QTime(w.hour, w.minute, w.second));
}

// MARK: The open event

QDateTime CalendarPage::moment() const
{
    const auto *e = opened();
    if (!e) return QDateTime::currentDateTime();
    return e->when.isWeekly ? QDateTime(QDate(2001, 1, 1), QTime(e->when.hour, e->when.minute, e->when.second), QTimeZone::UTC) : e->when.once.date();
}
void CalendarPage::setMoment(const QDateTime &t)
{
    const auto *e = opened();
    if (!e) return;
    setWhen(e->when.isWeekly ? ScheduledEvent::When::weekly(e->when.days, t.time().hour(), t.time().minute(), t.time().second()) : ScheduledEvent::When::at({double(t.toMSecsSinceEpoch()) / 1000}));
}
QString CalendarPage::time() const { return opened() ? dates.write(moment(), !isWeekly()) : QString(); }
bool CalendarPage::writeTime(const QString &text)
{
    const auto t = dates.read(text, moment(), !isWeekly());
    if (t && *t != moment()) setMoment(*t);
    return t.has_value();
}
QVariantList CalendarPage::stepTime(int cursor, int by)
{
    const auto s = dates.step(moment(), !isWeekly(), cursor, by);
    setMoment(s.time);
    return {s.start, s.start + s.length};
}
void CalendarPage::setWeekly(bool v)
{
    const auto *e = opened();
    if (!e || e->when.isWeekly == v) return;
    if (v) { const auto t = e->when.once.date(); setWhen(ScheduledEvent::When::weekly({weekday(t.date())}, t.time().hour(), t.time().minute(), t.time().second())); }
    else setWhen(ScheduledEvent::When::at({e->next(wallSeconds(), model->scheduler.zone()).value_or(std::floor(wallSeconds()) + 3600)}));
}
QVariantList CalendarPage::days() const
{
    QVariantList l;
    const auto *e = opened();
    for (int i = 0; i < 7; ++i) {
        const int d = (dates.firstDay - 1 + i) % 7 + 1;
        l.append(QVariantMap{{u"day"_s, d}, {u"title"_s, DateWords::weekday(d, true)}, {u"name"_s, DateWords::weekday(d)}, {u"on"_s, e && e->when.days.count(d) > 0}});
    }
    return l;
}
void CalendarPage::toggleDay(int day)
{
    const auto *e = opened();
    if (!e || !e->when.isWeekly) return;
    auto w = e->when;
    if (!w.days.erase(day)) w.days.insert(day);
    setWhen(w);
}
void CalendarPage::runNow() { if (const auto *e = opened(); e && e->command) model->context->commands()->run(Command(*e->command)); }

// MARK: The list

void CalendarPage::add()
{
    const auto now = QDateTime::currentDateTime();
    ScheduledEvent e;
    e.when = ScheduledEvent::When::at({double(now.toSecsSinceEpoch() + 3600 - now.time().minute() * 60 - now.time().second())});
    selected = e.id.toString(QUuid::WithoutBraces);
    model->scheduler.store.edit([&](auto &l) { l.append(e); });
}
void CalendarPage::duplicate(const QString &id)
{
    const auto *old = model->scheduler.store.find(QUuid(id));
    if (!old) return;
    auto e = *old;
    e.id = QUuid::createUuid();
    e.lastRun.reset();
    e.since = WallTime::now();
    selected = e.id.toString(QUuid::WithoutBraces);
    model->scheduler.store.edit([&](auto &l) { l.append(e); });
}
void CalendarPage::remove(const QString &id)
{
    auto &store = model->scheduler.store;
    const auto i = store.indexOf(QUuid(id));
    if (i < 0) return;
    auto l = store.items();
    l.removeAt(i);
    if (QUuid(id) == QUuid(selected)) selected = l.isEmpty() ? QString() : l[std::min(i, l.size() - 1)].id.toString(QUuid::WithoutBraces);
    store.set(l);
}
void CalendarPage::shift(const QString &id, int by)
{
    auto &store = model->scheduler.store;
    const auto i = store.indexOf(QUuid(id)), to = i + by;
    if (i >= 0 && to >= 0 && to < store.items().size()) store.edit([&](auto &l) { l.swapItemsAt(i, to); });
}
void CalendarPage::setOn(const QString &id, bool on) { model->scheduler.store.editItem(QUuid(id), [&](auto &e) { e.isOn = on; e.since = WallTime::now(); }); }
void CalendarPage::step(int by)
{
    const auto to = rows.indexOf(selected) + by;
    if (to >= 0 && to < rows.count()) select(rows.keyAt(int(to)));
}
QVariantList CalendarPage::limits()
{
    QVariantList l;
    for (const auto &[s, t] : std::initializer_list<std::pair<int, QString>>{{10, u"Skip late events"_s}, {60, u"Run up to 1 minute late"_s}, {300, u"Run up to 5 minutes late"_s}, {1800, u"Run up to 30 minutes late"_s}, {7200, u"Run up to 2 hours late"_s}}) l.append(QVariantMap{{u"value"_s, s}, {u"title"_s, t}});
    return l;
}
QVariantList CalendarPage::coming() const
{
    QVariantList l;
    const auto today = QDate::currentDate();
    for (const auto &c : model->scheduler.upcoming(6, model->scheduler.now())) l.append(QVariantMap{{u"time"_s, dates.coming(WallTime{c.time}.date(), today)}, {u"text"_s, title(c.event)}});
    return l;
}
QVariantList CalendarPage::done() const
{
    QVariantList l;
    for (const auto &e : model->scheduler.log().mid(0, 6)) { auto t = WallTime{e.time}.date().time(); t.setHMS(t.hour(), t.minute(), 0); l.append(QVariantMap{{u"time"_s, dates.time(t)}, {u"text"_s, e.text}, {u"isProblem"_s, !e.ok}}); }
    return l;
}

} // namespace amvon
