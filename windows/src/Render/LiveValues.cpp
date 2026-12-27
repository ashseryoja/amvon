#include "LiveValues.h"
#include "Core/DayTime.h"
#include "SlideParts.h"
#include <QFileInfo>
#include <QLocale>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>

namespace amvon {

namespace {
/// Timers publish only their text, so a timer counts as running while that text keeps changing.
bool isRunning(const QUuid &id, const LiveState &live)
{
    struct Seen { QString text; double changed = -1e9; };
    static QHash<QUuid, Seen> seen;
    const QString now = live.timerText().value(id);
    const auto i = seen.find(id);
    if (i == seen.end()) { seen.insert(id, {now}); return false; }
    const double t = steadySeconds();
    if (i->text != now) { *i = {now, t}; return !now.isEmpty(); }
    return t - i->changed < 1.6;
}
/// Whether a timer text such as "4:05" still has time on it; "0:00" and "-0:03" do not.
bool isPositive(const QString &s)
{
    if (s.startsWith(u'-') || s.startsWith(QChar(0x2212)) || s.startsWith(u'+')) return false;
    for (const QChar c : s) if (c.isNumber() && c.digitValue() != 0) return true;
    return false;
}
QList<WireMessage> links(const ProElement &e) { return e.raw.has(6) ? e.raw.messages(6) : QList<WireMessage>(); }
int kind(const WireMessage &m) { return m.fields.isEmpty() ? 0 : m.fields.first().number; }
QString notes(const std::optional<ProSlide> &s) { const auto n = s ? s->notesRTF() : std::nullopt; return n ? RichText::parse(*n).text : QString(); }
QString fileName(const QString &path) { return path.isEmpty() ? QString() : QFileInfo(path).completeBaseName(); }
QString recording(bool on) { return on ? QStringLiteral("Recording") : QStringLiteral("Not recording"); }

/// A time as `.pro` files describe it: hours, minutes, seconds and parts of a second, each left out, short (5), long (05), or gone while it is zero.
std::optional<QString> time(double value, const WireMessage &f)
{
    const auto tenths = qint64(std::round(qAbs(value) * 10)), whole = tenths / 10;
    qint64 style[4];
    for (int i = 0; i < 4; ++i) style[i] = f.integer(i + 1).value_or(0);
    // What is not shown is counted in the next smaller part, so nothing disappears.
    const qint64 hours = style[0] ? whole / 3600 : 0, minutes = style[1] ? (whole - hours * 3600) / 60 : 0, all[3] = {hours, minutes, whole - hours * 3600 - minutes * 60};
    QStringList parts;
    for (int i = 0; i < 3; ++i) {
        const auto s = style[i], v = all[i];
        if (!s || (s >= 3 && v == 0 && parts.isEmpty())) continue;
        parts.append((s == 2 || s == 4 || !parts.isEmpty()) && v < 10 ? u'0' + QString::number(v) : QString::number(v));
    }
    if (parts.isEmpty()) { if (!style[0] && !style[1] && !style[2] && !style[3]) return std::nullopt; parts.append(QStringLiteral("0")); }
    QString t = parts.join(u':');
    if (style[3] && !(f.boolean(7) && whole >= 60)) t += u'.' + QString::number(tenths % 10);
    return value < 0 && tenths > 0 ? u'-' + t : t;
}
/// Words around a time, such as "Starts in ${timer}". Without a place for the time only the time is shown.
QString fill(const std::optional<QString> &words, const QString &time)
{
    if (time.isEmpty() || !words || !words->contains(QStringLiteral("${"))) return time;
    static const QRegularExpression place(QStringLiteral("\\$\\{[^}]*\\}"));
    QString out;
    qsizetype at = 0;
    for (auto m = place.globalMatch(*words); m.hasNext();) { const auto x = m.next(); out += QStringView(*words).mid(at, x.capturedStart() - at); out += time; at = x.capturedEnd(); }
    return out + QStringView(*words).mid(at);
}
/// What is left of a video or a sound, in the format the text asks for.
QString remaining(double s, const std::optional<WireMessage> &m)
{
    const auto f = m ? m->message(1) : std::nullopt;
    const double whole = !f || f->integer(4).value_or(0) == 0 ? std::ceil(s) : s;
    const auto t = f ? time(whole, *f) : std::nullopt;
    return fill(m ? m->string(2) : std::nullopt, t.value_or(LiveValues::duration(s)));
}

// MARK: Clocks
/// Styles as in files: 0 none, 1 short, 2 medium, 3 long, 4 full. They follow the formats the user set in the system.
QString dayFormat(const QLocale &l, qint64 style)
{
    if (style == 1) return l.dateFormat(QLocale::ShortFormat);
    QString f = l.dateFormat(QLocale::LongFormat);
    if (style == 4) return f;
    static const QRegularExpression weekday(QStringLiteral("(^dddd?[,.]?\\s*)|([,.]?\\s*dddd?$)|(dddd?[,.]?\\s*)"));
    f.remove(weekday);
    if (style == 2) f.replace(QStringLiteral("MMMM"), QStringLiteral("MMM"));
    return f.trimmed();
}
QString timeFormat(const QLocale &l, qint64 style, bool full)
{
    QString f = l.timeFormat(QLocale::ShortFormat);
    if (full) { static const QRegularExpression half(QStringLiteral("\\s*\\b(AP|ap|Ap|A|a)\\b\\s*")); f.remove(half); f.replace(u'h', u'H'); }
    if (style >= 2 && !f.contains(u's')) {
        const auto m = f.lastIndexOf(u'm');
        const auto between = f.indexOf(QRegularExpression(QStringLiteral("[^hHm\\s]")), f.indexOf(QRegularExpression(QStringLiteral("[hH]"))));
        if (m >= 0) f.insert(m + 1, (between >= 0 && between < m ? QString(f[between]) : QStringLiteral(":")) + QStringLiteral("ss"));
    }
    if (style >= 3) f += style == 4 ? QStringLiteral(" tttt") : QStringLiteral(" t");
    return f;
}
/// Follows the clock format of the element: date and time styles, and 24 hours if asked for.
QString clockText(const QDateTime &d, const std::optional<WireMessage> &f)
{
    const QLocale l = QLocale::system();
    if (!f || f->fields.isEmpty()) return l.toString(d.time(), timeFormat(l, 1, false));
    const auto day = std::clamp<qint64>(f->integer(2).value_or(0), 0, 4);
    auto hours = std::clamp<qint64>(f->integer(3).value_or(0), 0, 4);
    if (!day && !hours) hours = 1;
    QStringList o;
    if (day) o.append(l.toString(d.date(), dayFormat(l, day)));
    if (hours) o.append(l.toString(d, timeFormat(l, hours, f->boolean(4))));
    return o.join(QStringLiteral(", "));
}
} // namespace

// MARK: Linked text
std::optional<ProElement> LiveValues::other(const QString &id, const QString &name, const ProSlide &in)
{
    const auto all = in.elements();
    if (!id.isEmpty()) for (const auto &e : all) if (sameID(e.id(), id)) return e;
    if (!name.isEmpty()) for (const auto &e : all) if (e.name().compare(name, Qt::CaseInsensitive) == 0) return e;
    return std::nullopt;
}
std::optional<QUuid> LiveValues::timer(const WireMessage &m) const { return timer(m.message(1).value_or(WireMessage()).string(1).value_or(QString()), m.string(2).value_or(QString())); }
std::optional<QUuid> LiveValues::timer(const QString &id, const QString &name) const
{
    const auto *t = ProReference{id, name}.find(context->workspace()->timers.items());
    return t ? std::optional(t->id) : std::nullopt;
}
std::optional<RichText> LiveValues::text(const ProElement &e, const ProSlide *in) const
{
    std::optional<WireMessage> link;
    for (const auto &l : links(e)) if (kind(l) != 9) { link = l; break; }
    if (!link) return std::nullopt;
    std::optional<QString> value;
    if (const auto m = link->message(2)) {
        if (in) if (const auto o = other(m->message(1).value_or(WireMessage()).string(1).value_or(QString()), m->string(2).value_or(QString()), *in)) value = RichText::plain(*o);
    } else value = string(*link);
    if (!value) return std::nullopt;
    // ProPresenter stores no words for a live text, only how they would look.
    auto style = RichText::baseStyle(e);
    if (const auto m = link->message(3)) if (const auto id = timer(*m)) if (const auto c = timerColor(*id, *m)) { style.character.color = *c; style.character.fill.reset(); }
    return RichText(*value, style);
}
const ProPresentation *LiveValues::document() const
{
    const auto &s = context->live()->slide();
    if (!s || s->document.isEmpty()) return nullptr;
    auto *d = context->documents()->document(s->document);
    return d ? &d->content() : nullptr;
}
const ProCue *LiveValues::cue() const { const auto *d = document(); return d ? d->cue(context->live()->slide()->cueID) : nullptr; }
/// Song credits as stored in the presentation: title, author, publisher and number.
static QString credits(const ProPresentation *d)
{
    const auto c = d ? d->raw.message(14) : std::nullopt;
    if (!c) return {};
    QStringList place, all;
    if (const auto y = c->integer(5)) place.append(QStringLiteral("© %1").arg(*y));
    if (const auto p = c->string(4)) place.append(*p);
    const auto n = c->integer(6).value_or(0);
    for (const auto &s : {c->string(3).value_or(QString()), c->string(1).value_or(QString()), place.join(u' '), n > 0 ? QStringLiteral("CCLI %1").arg(n) : QString()}) if (!s.isEmpty()) all.append(s);
    return all.join(u'\n');
}
std::optional<QString> LiveValues::string(const WireMessage &link) const
{
    const auto &live = *context->live();
    const int n = kind(link);
    if (!n) return std::nullopt;
    const auto m = link.message(n);
    const auto which = m ? m->integer(1).value_or(0) : 0;
    const auto &on = live.slide();
    switch (n) {
    case 3: {
        // A song from another computer may name a timer nobody has here: its stored text stays.
        const auto id = m ? timer(*m) : std::nullopt;
        if (!id) return std::nullopt;
        std::optional<QString> t;
        if (const auto s = live.timerSeconds().constFind(*id); s != live.timerSeconds().constEnd()) if (const auto f = m->message(3)) t = time(*s, *f);
        return fill(m->string(4), t ? *t : live.timerText().value(*id));
    }
    case 4: return clockText(QDateTime::currentDateTime(), m ? m->message(5) : std::nullopt);
    case 10: {
        const auto s = !on ? std::nullopt : which == 1 ? on->next : std::optional(on->slide);
        switch (m ? m->integer(2).value_or(0) : 0) {
        case 1: return notes(s);
        case 2: { const auto o = s ? other({}, m->string(4).value_or(QString()), *s) : std::nullopt; return o ? RichText::plain(*o) : QString(); }
        default: return s ? words(*s) : QString();
        }
    }
    case 11: return QString(); // the stage message of ProPresenter, which has no counterpart
    case 12: return live.videoRemaining() ? remaining(*live.videoRemaining(), m) : QString();
    case 23: return live.audioRemaining() ? remaining(*live.audioRemaining(), m) : QString();
    case 14: return credits(document());
    case 15: return which == 1 || which == 2 ? std::nullopt : std::optional(on ? on->groupName : QString());
    case 17: return notes(on ? std::optional(on->slide) : std::nullopt);
    case 20: return m && m->has(2) ? std::nullopt : std::optional(recording(live.isRecording()));
    case 22:
        if (!on) return QString();
        return QString::number(which == 1 ? on->total - on->index - 1 : which == 2 ? on->total : on->index + 1);
    case 24: { const auto &s = which == 1 ? live.announcement() : on; return s ? fileName(s->document) : QString(); }
    case 25: {
        if (which == 1) return std::nullopt;
        const auto *c = cue();
        const auto l = c ? c->label() : std::nullopt;
        return l ? l->text : QString();
    }
    case 33: return live.timecode();
    default: return std::nullopt;
    }
}
QString LiveValues::words(const ProSlide &s)
{
    struct Box { ProRect at; QString text; };
    QList<Box> all;
    for (const auto &e : s.elements()) if (!e.isHidden() && e.rtf()) if (const auto t = RichText::plain(e).trimmed(); !t.isEmpty()) all.append({e.frame(), t});
    std::stable_sort(all.begin(), all.end(), [](const Box &a, const Box &b) { return a.at.y != b.at.y ? a.at.y < b.at.y : a.at.x < b.at.x; });
    QStringList o;
    for (const auto &b : std::as_const(all)) o.append(b.text);
    return o.join(u'\n');
}
/// A text with a time format of its own brings its colours too; the others follow the look of timers.
std::optional<ProColor> LiveValues::timerColor(const QUuid &id, const WireMessage &link) const
{
    const auto &live = *context->live();
    if (!link.has(3)) { const auto c = live.timerColor().constFind(id); return c == live.timerColor().constEnd() ? std::nullopt : std::optional(*c); }
    const auto now = live.timerSeconds().constFind(id);
    if (now == live.timerSeconds().constEnd()) return std::nullopt;
    // A countdown reaches its colours from above, a timer that counts up from below.
    const auto *t = context->workspace()->timers.find(id);
    const bool countsUp = t && t->kind.type == TimerSpec::Kind::Type::Elapsed;
    std::optional<WireMessage> best;
    double at = 0;
    for (const auto &m : link.messages(5)) {
        const double x = m.real(1).value_or(0);
        if (countsUp ? *now < x : *now > x) continue;
        if (!best || (countsUp ? x >= at : x < at)) { best = m; at = x; }
    }
    const auto c = best ? best->message(2) : std::nullopt;
    return c ? std::optional(ProColor(*c)) : std::nullopt;
}
ProSlide LiveValues::withTimers(const ProSlide &s) const
{
    auto all = s.elements();
    bool any = false;
    for (auto &e : all) {
        if (!linkedTimer(e)) continue;
        auto t = text(e, &s);
        if (!t) continue;
        const auto style = RichText::baseStyle(e);
        if (t->isEmpty()) { const auto l = textLink(e); const auto m = l ? l->message(3) : std::nullopt; *t = RichText(fill(m ? m->string(4) : std::nullopt, QStringLiteral("0:00")), style); }
        e.setRtf(t->rtf());
        any = true;
    }
    if (!any) return s;
    ProSlide o = s;
    o.setElements(all);
    return o;
}
bool LiveValues::showsTenths(const ProSlide &s)
{
    for (const auto &e : s.elements()) for (const auto &l : links(e)) if (l.at({3, 3}).value_or(WireMessage()).integer(4).value_or(0) != 0) return true;
    return false;
}

// MARK: Conditions
bool LiveValues::isVisible(const ProElement &e, const ProSlide *in) const
{
    if (e.isHidden()) return false;
    const auto v = e.raw.has(6) ? visibility(e) : std::nullopt;
    if (!v) return true;
    int yes = 0, no = 0;
    for (const auto &c : v->conditions) if (const auto r = holds(c, in)) ++(*r ? yes : no);
    if (!yes && !no) return true;
    return v->mode == ProVisibility::Mode::All ? no == 0 : v->mode == ProVisibility::Mode::Any ? yes > 0 : yes == 0;
}
/// Nothing for a condition this app cannot judge, which then does not count.
std::optional<bool> LiveValues::holds(const ProVisibility::Condition &c, const ProSlide *in) const
{
    using K = ProVisibility::Condition::Kind;
    using P = ProVisibility::Playing;
    const auto &live = *context->live();
    const auto playing = [&](std::optional<double> left, OutputLayer layer, const std::optional<LiveMedia> &on) {
        const bool has = left.value_or(0) > 0, loops = on && on->item.playback == PlaybackMode::Loop;
        const auto runs = [&] { const auto s = context->playback ? context->playback->playback(layer) : std::nullopt; return s ? s->isPlaying : has; };
        switch (c.playing) {
        case P::HasTimeLeft: return has;
        case P::HasEnded: return on && !has;
        case P::IsRunning: return runs();
        case P::IsStopped: return !runs();
        case P::IsLooping: return loops;
        case P::IsNotLooping: return !loops;
        }
        return false;
    };
    switch (c.kind) {
    case K::Element: {
        const auto o = in ? other(c.id, c.name, *in) : std::nullopt;
        if (!o) return std::nullopt;
        const auto t = text(*o, in);
        return c.on != (t ? t->text : RichText::plain(*o)).trimmed().isEmpty();
    }
    case K::Timer: {
        const auto id = timer(c.id, c.name);
        if (!id) return std::nullopt;
        const QString t = live.timerText().value(*id);
        switch (c.playing) {
        case P::HasTimeLeft: return isPositive(t);
        case P::HasEnded: return !t.isEmpty() && !isPositive(t);
        case P::IsRunning: return isRunning(*id, live);
        case P::IsStopped: return !isRunning(*id, live);
        default: return std::nullopt;
        }
    }
    case K::Video: return playing(live.videoRemaining(), OutputLayer::Media, live.media());
    case K::Audio: return playing(live.audioRemaining(), OutputLayer::Audio, live.audio());
    case K::Recording: return live.isRecording() == c.on;
    case K::VideoInput: {
        int i = 0, found = -1;
        for (const auto &p : context->workspace()->media.items()) for (const auto &m : p.items) if (m.kind == MediaItem::Kind::Input) { if (live.videoInput() == m.id && found < 0) found = i; ++i; }
        return (found == c.index) == c.on;
    }
    case K::Other: break;
    }
    return std::nullopt;
}
bool LiveValues::followsClock(const ProSlide &s)
{
    for (const auto &e : s.elements()) {
        if (!e.raw.has(6)) continue;
        for (const auto &l : links(e)) if (kind(l) == 4) return true;
        if (const auto v = visibility(e)) for (const auto &c : v->conditions) if (c.playing == ProVisibility::Playing::IsRunning || c.playing == ProVisibility::Playing::IsStopped) return true;
    }
    return false;
}

LiveContent LiveValues::content(const ProElement &e, const ProSlide &in) const
{
    LiveContent c;
    if (!e.raw.has(6)) return c;
    if (e.rtf()) c.text = text(e, &in);
    c.isVisible = isVisible(e, &in);
    const auto &live = *context->live();
    for (const auto &l : links(e)) {
        const int n = kind(l);
        const auto m = l.message(n);
        const auto which = m ? m->integer(1).value_or(0) : 0;
        if (n == 13) { if (const auto &s = live.slide()) c.slide = which == 1 ? s->next : std::optional(s->slide); }
        else if (n == 16 && !which) c.fill = groupColor();
        else if (n == 21) c.fill = live.isRecording() ? ProColor(0.9, 0.2, 0.2) : ProColor(0.35, 0.35, 0.35);
        else if (n == 26 && !which) { const auto *q = cue(); const auto label = q ? q->label() : std::nullopt; c.fill = label ? label->color : std::nullopt; }
    }
    return c;
}
std::optional<ProColor> LiveValues::groupColor() const
{
    const auto &s = context->live()->slide();
    if (!s) return std::nullopt;
    if (const auto *d = document()) for (const auto &g : d->groups) if (g.name() == s->groupName) { if (const auto c = g.color()) return c; break; }
    for (const auto &g : context->workspace()->groupColors.items()) if (g.name == s->groupName) return g.color;
    return std::nullopt;
}
QStringList LiveValues::signature(const ProSlide &s) const
{
    QStringList o;
    for (const auto &e : s.elements()) {
        if (!e.raw.has(6)) continue;
        if (!isVisible(e, &s)) { o.append(QString(QChar(0))); continue; }
        const auto t = text(e, &s);
        o.append(t ? t->text : QString());
    }
    return o;
}
QString LiveValues::duration(double s)
{
    const auto t = qint64(std::ceil(qAbs(s)));
    const auto two = [](qint64 v) { return QStringLiteral("%1").arg(v, 2, 10, QLatin1Char('0')); };
    const QString x = t >= 3600 ? QString::number(t / 3600) + u':' + two(t / 60 % 60) + u':' + two(t % 60) : QString::number(t / 60) + u':' + two(t % 60);
    return s < 0 ? u'-' + x : x;
}
QString LiveValues::clock() { return clockText(QDateTime::currentDateTime(), std::nullopt); }

// MARK: Builds
static double length(const Transition &t) { return t.kind == Transition::Kind::Cut ? 0 : qMax(0.0, t.duration); }
/// A record whose effect is switched off does not count, except a cut: that one is always stored as switched off.
static std::optional<Transition> stored(const WireMessage &record)
{
    const auto effect = record.message(3);
    if (!effect) return std::nullopt;
    const auto t = transitionFrom(record);
    return t.kind == Transition::Kind::Cut || effect->boolean(2) ? std::optional(Transition{t.kind, qBound(0.0, t.duration, 60.0)}) : std::nullopt;
}
BuildSchedule::BuildSchedule(const ProSlide &slide)
{
    struct Build { QString id, element; bool isIn; ProBuild::Start start; double delay; Transition transition; };
    QList<Build> rest, ordered;
    const auto elements = slide.elements();
    for (const bool isIn : {true, false})
        for (const auto &e : elements) {
            const int field = isIn ? 2 : 3;
            const auto raw = e.raw.message(field);
            if (!raw || raw->isEmpty()) continue;
            const auto b = isIn ? buildIn(e) : buildOut(e);
            if (!b) continue;
            const auto t = raw->message(5);
            rest.append({b->id, e.id(), isIn, b->start, qMax(0.0, b->delay), (t ? stored(*t) : std::nullopt).value_or(Transition{Transition::Kind::Cut, 0})});
        }
    if (rest.isEmpty()) return;
    // The stored order names builds; some files name elements. Builds missing from it follow at the end.
    for (const auto &id : buildOrder(slide)) {
        const auto named = [&](const Build &b) { return sameID(b.id, id) || sameID(b.element, id); };
        for (const auto &b : std::as_const(rest)) if (named(b)) ordered.append(b);
        rest.removeIf(named);
    }
    ordered += rest;
    int step = 0;
    double begin = 0, end = 0;
    for (const auto &b : std::as_const(ordered)) {
        switch (b.start) {
        case ProBuild::Start::OnClick: ++step; begin = b.delay; break;
        case ProBuild::Start::WithPrevious: begin += b.delay; break;
        case ProBuild::Start::AfterPrevious: begin = end + b.delay; break;
        case ProBuild::Start::WithSlide:
            events.append({b.element, b.isIn, 0, b.delay, b.transition});
            if (step == 0) { begin = b.delay; end = b.delay + length(b.transition); }
            continue;
        }
        end = begin + length(b.transition);
        events.append({b.element, b.isIn, step, begin, b.transition});
    }
    clicks = step;
}
bool BuildSchedule::has(const QString &e) const { for (const auto &x : events) if (x.element == e) return true; return false; }
bool BuildSchedule::isShown(const QString &element, int step) const
{
    const Event *first = nullptr, *done = nullptr;
    for (const auto &e : events) {
        if (e.element != element) continue;
        if (!first) first = &e;
        if (e.step <= step && (!done || e.step > done->step || (e.step == done->step && e.begin > done->begin))) done = &e;
    }
    return !first || (done ? done->isIn : !first->isIn);
}
namespace builds {
static bool next(std::optional<LiveSlide> s, const std::function<void(const std::optional<LiveSlide> &)> &put)
{
    if (!s || s->buildStep >= BuildSchedule(s->slide).clicks) return false;
    ++s->buildStep;
    put(s);
    return true;
}
bool advance(LiveState *live) { return next(live->slide(), [&](const auto &s) { live->setSlide(s); }); }
bool advanceAnnouncement(LiveState *live) { return next(live->announcement(), [&](const auto &s) { live->setAnnouncement(s); }); }
std::optional<Transition> ownTransition(const ProSlide &s) { const auto m = s.raw.message(5); return m ? stored(*m) : std::nullopt; }
}

// MARK: Stage
StageValues::Value StageValues::value(const StageLayoutSpec::Content &c) const
{
    using T = StageLayoutSpec::Content::Type;
    const auto &on = *context->live();
    const auto &s = on.slide();
    const LiveValues live(context);
    const auto text = [](const QString &t, const std::optional<ProColor> &color = std::nullopt) { Value v; v.kind = Value::Kind::Text; v.text = t; v.color = color; return v; };
    const auto slide = [&](const std::optional<ProSlide> &x) { Value v; if (x) { v.kind = Value::Kind::Slide; v.slide = live.withTimers(*x); } return v; };
    const auto next = s ? s->next : std::nullopt;
    switch (c.type) {
    case T::Text: return text(c.text);
    case T::CurrentSlideText: return text(s ? LiveValues::words(live.withTimers(s->slide)) : QString());
    case T::NextSlideText: return text(next ? LiveValues::words(live.withTimers(*next)) : QString());
    case T::CurrentSlideImage: return slide(s ? std::optional(s->slide) : std::nullopt);
    case T::NextSlideImage: return slide(next);
    case T::CurrentNotes: return text(notes(s ? std::optional(s->slide) : std::nullopt));
    case T::NextNotes: return text(notes(next));
    case T::Clock: return text(LiveValues::clock());
    case T::Timer: { const auto k = on.timerColor().constFind(c.id); return text(on.timerText().value(c.id), k == on.timerColor().constEnd() ? std::nullopt : std::optional(*k)); }
    case T::VideoCountdown: return text(on.videoRemaining() ? LiveValues::duration(*on.videoRemaining()) : QString());
    case T::AudioCountdown: return text(on.audioRemaining() ? LiveValues::duration(*on.audioRemaining()) : QString());
    case T::StageMessage: return {}; // kept only so that older layouts can be read
    case T::ScreenPreview: { Value v; if (const auto *x = context->workspace()->screens.find(c.id); x && !x->isStage) { v.kind = Value::Kind::Screen; v.screen = c.id; } return v; }
    case T::GroupName: return text(s ? s->groupName : QString());
    case T::SlideCount: return text(s ? QStringLiteral("%1 / %2").arg(s->index + 1).arg(s->total) : QString());
    case T::PresentationName: return text(s ? fileName(s->document) : QString());
    case T::ChordChart: { Value v; if (const auto f = chart()) { v.kind = Value::Kind::File; v.text = *f; } return v; }
    case T::Timecode: return text(on.timecode());
    case T::CaptureStatus: return text(recording(on.isRecording()), on.isRecording() ? std::optional(ProColor(1, 0.28, 0.24)) : std::nullopt);
    }
    return {};
}
/// The chart attached to the slide, else the one of the whole presentation. Both are references to a picture or PDF.
std::optional<QString> StageValues::chart() const
{
    const auto &s = context->live()->slide();
    if (!s) return std::nullopt;
    auto *d = s->document.isEmpty() ? nullptr : context->documents()->document(s->document);
    for (const auto &m : {s->slide.raw.message(4), d ? d->content().raw.message(9) : std::nullopt}) {
        const auto t = m ? m->string(1) : std::nullopt;
        if (!t || t->isEmpty()) continue;
        const QUrl u = t->contains(QStringLiteral("://")) ? QUrl(*t) : QUrl::fromLocalFile(*t);
        if (const auto f = context->resolve(u)) return f;
    }
    return std::nullopt;
}
StageLayoutSpec StageValues::layout(const QUuid &screen, const Workspace &ws)
{
    if (const auto *s = ws.screens.find(screen); s && s->stageLayout) if (const auto *l = ws.stageLayouts.find(*s->stageLayout)) return *l;
    if (!ws.stageLayouts.items().isEmpty()) return ws.stageLayouts.items().first();
    static const StageLayoutSpec own = builtIn().first();
    return own;
}
QList<StageLayoutSpec> StageValues::builtIn()
{
    using T = StageLayoutSpec::Content::Type;
    using A = ProElement::Alignment;
    const ProColor soft(0.62, 0.62, 0.60), next(0.96, 0.78, 0.42), time(0.55, 0.86, 0.62), white = ProColor::white();
    const QString medium = QStringLiteral("Helvetica Neue Medium"), bold = QStringLiteral("Helvetica Neue Bold"), plain = QStringLiteral("Helvetica Neue");
    const auto box = [](T t, const ProRect &f, double size, const ProColor &c, A a, const QString &font) {
        StageLayoutSpec::Box b; b.content.type = t; b.frame = f; b.size = size; b.color = c; b.alignment = int(a); b.font = font; return b;
    };
    const auto layout = [](const QString &name, const QList<StageLayoutSpec::Box> &boxes) { StageLayoutSpec l; l.name = name; l.boxes = boxes; return l; };
    return {
        // For the band: the words now, the words after that, and where we are in the song.
        layout(QStringLiteral("Now and next"), {box(T::GroupName, {60, 36, 700, 84}, 54, soft, A::Left, medium), box(T::SlideCount, {760, 36, 400, 84}, 54, soft, A::Center, plain), box(T::Clock, {1160, 36, 700, 84}, 54, time, A::Right, medium),
                                                box(T::CurrentSlideText, {60, 140, 1800, 540}, 130, white, A::Center, bold), box(T::NextSlideText, {60, 710, 1800, 230}, 74, next, A::Center, plain)}),
        // For singers far from the screen: nothing but the words, as large as they fit.
        layout(QStringLiteral("Large words"), {box(T::CurrentSlideText, {40, 30, 1840, 800}, 220, white, A::Center, bold), box(T::NextSlideText, {40, 850, 1840, 200}, 70, next, A::Center, plain)}),
        // For a speaker: notes, the slide the audience sees, time and countdowns.
        layout(QStringLiteral("Speaker"), {box(T::Clock, {60, 40, 560, 170}, 140, time, A::Left, bold), box(T::VideoCountdown, {680, 40, 560, 170}, 120, next, A::Center, bold), box(T::SlideCount, {1300, 40, 560, 170}, 90, soft, A::Right, plain),
                                           box(T::CurrentNotes, {60, 240, 1160, 680}, 64, white, A::Left, plain), box(T::CurrentSlideImage, {1280, 240, 580, 326}, 40, white, A::Center, plain), box(T::NextSlideImage, {1280, 594, 580, 326}, 40, white, A::Center, plain)})};
}

} // namespace amvon
