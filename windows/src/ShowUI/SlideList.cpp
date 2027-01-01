#include "SlideList.h"
#include "Core/Words.h"
#include <algorithm>

namespace amvon {

SlideList::SlideList(AppContext *c, const SlideLooks *l, QObject *parent) : RowModel(parent), context(c), looks(l)
{
    connect(looks, &SlideLooks::changed, this, [this](const QHash<QString, SlideLooks::Changes> &slides) {
        for (int i = 0; i < rows.size(); ++i) {
            const auto c = slides.value(rows[i].info->key);
            QList<int> roles;
            if (c & SlideLooks::Words) roles << WordsRole << SpokenRole;
            if (c & SlideLooks::Signs) roles << SignsRole << SpokenRole;
            if (c & SlideLooks::Picture) roles << PictureRole;
            if (!roles.isEmpty()) touch(i, roles);
        }
    });
}

// MARK: The presentation
void SlideList::setDocument(PresentationDocument *d)
{
    doc = d;
    infos.clear();
    target = {};
    setEntries({});
}
void SlideList::rebuild()
{
    if (!doc) return;
    setEntries(entriesOf(doc->content(), doc->arrangement(), groupKeys(), infos));
    tallest = 0;
    for (const auto &e : std::as_const(rows)) if (e.info->slide) { const auto s = e.info->slide->size(); const double a = s.width / qMax(1.0, s.height); tallest = tallest > 0 ? qMin(tallest, a) : a; }
    if (tallest <= 0) tallest = 16.0 / 9;
}
QHash<QString, QString> SlideList::groupKeys() const
{
    QHash<QString, QString> r;
    for (const auto &g : context->workspace()->groupColors.items()) if (g.key && !r.contains(g.name)) r.insert(g.name, g.key->toUpper());
    return r;
}
QList<SlideEntry> SlideList::entriesOf(const ProPresentation &p, const std::optional<QString> &arrangement, const QHash<QString, QString> &keys, QHash<QString, std::shared_ptr<const SlideInfo>> &cache)
{
    QHash<QString, const ProCue *> cues;
    cues.reserve(p.cues.size());
    for (const auto &c : p.cues) if (const auto k = keyOf(c.id()); !cues.contains(k)) cues.insert(k, &c);
    QList<SlideEntry> out;
    QHash<QString, int> seen;
    QHash<QString, std::shared_ptr<const SlideInfo>> fresh;
    const auto running = order::runningGroups(p, arrangement);
    for (int n = 0; n < running.size(); ++n) {
        const auto &g = running[n];
        QList<std::pair<QString, const ProCue *>> here;
        for (const auto &id : g.cueIDs()) if (const auto k = keyOf(id); const auto *c = cues.value(k)) here.append({k, c});
        const auto code = g.hotKey();
        const auto own = code ? ProKey::name(*code) : std::nullopt;
        const SlideEntry::Group tag{g.id(), g.name(), g.color(), own ? *own : keys.value(g.name()), n, int(here.size())};
        for (int i = 0; i < here.size(); ++i) {
            const auto &[k, c] = here[i];
            auto info = fresh.value(k);
            if (!info) { info = cache.value(k); if (!info || !(info->cue == *c)) info = std::make_shared<const SlideInfo>(*c, p.isScripture(*c)); fresh.insert(k, info); }
            const int again = seen[k]++;
            out.append({again == 0 ? k : k + u'#' + QString::number(again), int(out.size()), tag, i, info});
        }
    }
    cache = fresh;
    return out;
}

// MARK: The rows
void SlideList::setEntries(const QList<SlideEntry> &next)
{
    take(next, [](const SlideEntry &e) { return e.id; }, [](const SlideEntry &a, const SlideEntry &b) {
        QList<int> r;
        if (a.position != b.position) r << NumberRole << TypedRole << SpokenRole;
        if (a.info != b.info) r << PictureRole << ShapeRole << SymbolRole << CountingRole << LabelRole << LabelColorRole << HotKeyRole << EnabledRole << SignsRole << WordsRole << SpokenRole;
        if (a.group != b.group || a.indexInGroup != b.indexInGroup) r << GroupNameRole << GroupColorRole << OpensRole << ClosesRole << HotKeyRole << SpokenRole;
        return r;
    });
    places.clear();
    for (int i = 0; i < rows.size(); ++i) places.insert(rows[i].id, i);
}
void SlideList::setPicked(const Cues &ids)
{
    const auto old = std::exchange(picked, ids);
    for (const auto &id : old) if (!picked.contains(id)) touchID(id, {SelectedRole});
    for (const auto &id : std::as_const(picked)) if (!old.contains(id)) touchID(id, {SelectedRole});
}
void SlideList::setOnAir(const QString &now, const QString &over)
{
    static const QList<int> roles{LiveRole, AnnouncedRole, SpokenRole};
    if (const QString was = live; was != now) { live = now; touchID(was, roles); touchID(now, roles); }
    if (const QString was = announced; was != over) { announced = over; touchID(was, roles); touchID(over, roles); }
}
void SlideList::setTyped(const QString &number)
{
    const QString was = std::exchange(typed, number);
    touch(was.toInt() - 1, {TypedRole});
    touch(number.toInt() - 1, {TypedRole});
}
void SlideList::setMark(const Mark &m)
{
    if (m == target) return;
    const QString was = target.id;
    target = m;
    touchID(was, {MarkRole});
    touchID(m.id, {MarkRole});
}

// MARK: What a row shows
QHash<int, QByteArray> SlideList::roleNames() const
{
    return {{KeyRole, "key"}, {NumberRole, "number"}, {PictureRole, "picture"}, {SymbolRole, "symbol"}, {CountingRole, "counting"}, {GroupNameRole, "groupName"}, {GroupColorRole, "groupColor"}, {OpensRole, "opens"},
            {ClosesRole, "closes"}, {LabelRole, "label"}, {LabelColorRole, "labelColor"}, {HotKeyRole, "hotKey"}, {EnabledRole, "isOn"}, {SignsRole, "signs"}, {WordsRole, "words"}, {SelectedRole, "picked"},
            {LiveRole, "live"}, {AnnouncedRole, "announced"}, {TypedRole, "typed"}, {MarkRole, "mark"}, {SpokenRole, "spoken"}, {ShapeRole, "shape"}};
}
static QVariantMap sign(const QString &symbol, const QString &tip, const char *tone, const QString &words = {}) { return {{QStringLiteral("symbol"), symbol}, {QStringLiteral("tip"), tip}, {QStringLiteral("tone"), QString::fromLatin1(tone)}, {QStringLiteral("words"), words}}; }
/// Small signs: what the slide starts, and what needs attention.
static QVariantList signsOf(const SlideInfo &i, const std::optional<SlideFacts> &f)
{
    QVariantList out;
    if (f && f->overflows) out.append(sign(QStringLiteral("text.badge.xmark"), QStringLiteral("The text does not fit and will be cut off"), "warn"));
    if (f && !f->missing.isEmpty()) out.append(sign(QStringLiteral("questionmark.folder"), QStringLiteral("File not found: ") + f->missing.join(QStringLiteral(", ")), "warn"));
    struct Shown { QString symbol, title; bool on; };
    QList<Shown> list;
    for (const auto &b : i.badges) {
        const auto same = std::find_if(list.begin(), list.end(), [&](const Shown &s) { return s.symbol == b.symbol; });
        if (same != list.end()) { same->title += u'\n' + b.title; same->on |= b.isEnabled; }
        else list.append({b.symbol, b.title + (b.isEnabled ? QString() : QStringLiteral(" (off)")), b.isEnabled});
    }
    for (const auto &s : list.mid(0, 4)) out.append(sign(s.symbol, s.title, s.on ? "ink3" : "ink4"));
    if (list.size() > 4) out.append(sign({}, {}, "ink3", QStringLiteral("+%1").arg(list.size() - 4)));
    if (i.transition) out.append(sign(QStringLiteral("square.on.square.dashed"), QStringLiteral("Own transition: ") + text(*i.transition), "ink3"));
    if (i.advance) {
        const bool first = i.advance->target == ProAdvance::Target::First;
        out.append(sign(first ? QStringLiteral("repeat") : QStringLiteral("forward.end"), (first ? QStringLiteral("Starts again after %1 s") : QStringLiteral("Next slide after %1 s")).arg(numbers::text(i.advance->seconds, 3)), "ink3", numbers::text(i.advance->seconds, 1)));
    }
    return out;
}
static QColor colorOf(const std::optional<ProColor> &c) { return c ? c->color() : QColor(Qt::transparent); }
QVariant SlideList::data(const QModelIndex &at, int role) const
{
    if (!at.isValid() || at.row() >= rows.size()) return {};
    const auto &e = rows[at.row()];
    const auto &i = *e.info;
    switch (role) {
    case KeyRole: return e.id;
    case NumberRole: return e.position + 1;
    case PictureRole: { const auto p = looks->picture(i); return p ? QVariant::fromValue(*p) : QVariant(); }
    case ShapeRole: { if (!i.slide) return 16.0 / 9; const auto z = i.slide->size(); return z.width / qMax(1.0, z.height); }
    case SymbolRole: return i.slide ? QString() : i.badges.isEmpty() ? QStringLiteral("rectangle.dashed") : i.badges.first().symbol;
    case CountingRole: return i.hasTimer;
    case GroupNameRole: return e.group.name;
    case GroupColorRole: return colorOf(e.group.color);
    case OpensRole: return e.opensGroup();
    case ClosesRole: return e.closesGroup();
    case LabelRole: return i.label ? i.label->text : QString();
    case LabelColorRole: return colorOf(i.label ? i.label->color : std::nullopt);
    case HotKeyRole: return e.key();
    case EnabledRole: return i.isEnabled;
    case SignsRole: return signsOf(i, facts(e));
    case WordsRole: { const auto f = facts(e); return f ? f->text : QString(); }
    case SelectedRole: return picked.contains(e.id);
    case LiveRole: return live == e.id;
    case AnnouncedRole: return announced == e.id;
    case TypedRole: return !typed.isEmpty() && typed == QString::number(e.position + 1);
    case MarkRole: return target.id == e.id ? int(target.place) : 0;
    case SpokenRole: {
        const auto f = facts(e);
        QStringList s{QStringLiteral("Slide %1").arg(e.position + 1), e.group.name};
        if (i.label) s.append(i.label->text);
        if (f) s.append(f->text);
        if (live == e.id) s.append(QStringLiteral("On air"));
        if (announced == e.id) s.append(QStringLiteral("On air as an announcement"));
        if (!i.isEnabled) s.append(QStringLiteral("Disabled"));
        if (f && f->overflows) s.append(QStringLiteral("Text does not fit"));
        s.removeAll(QString());
        return s.join(QStringLiteral(", "));
    }
    default: return {};
    }
}

} // namespace amvon
