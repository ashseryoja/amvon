#include "TimelinePage.h"
#include "Core/Words.h"
#include <QFileInfo>
#include <QPainter>
#include <algorithm>
#include <cmath>

namespace amvon {

using namespace Qt::StringLiterals;

TimelinePage::TimelinePage(QObject *parent) : QObject(parent), model(AutomationModel::instance())
{
    auto *docs = model->context->documents();
    if (!line()) {
        const auto &known = player().library.store.items();
        if (const auto *d = docs->current()) player().open(d->path());
        else if (!known.isEmpty()) player().open(player().library.file(known.last()));
    }
    connect(&player(), &TimelinePlayer::timelineChanged, this, [this] { update(); emit playingChanged(); });
    connect(&player(), &TimelinePlayer::playingChanged, this, &TimelinePage::playingChanged);
    connect(&player(), &TimelinePlayer::positionChanged, this, &TimelinePage::positionChanged);
    connect(&player(), &TimelinePlayer::spanChanged, this, &TimelinePage::spanChanged);
    connect(&player(), &TimelinePlayer::jumped, this, &TimelinePage::jumped);
    connect(docs, &DocumentStore::currentChanged, this, &TimelinePage::changed);
    update();
}
QString TimelinePage::other() const
{
    const auto *d = model->context->documents()->current();
    return !d || !line() || files::same(player().library.file(*line()), d->path()) ? QString() : TimelineLibrary::nameOf(d->path());
}
void TimelinePage::openOther() { if (const auto *d = model->context->documents()->current()) player().open(d->path()); }

void TimelinePage::update()
{
    QList<RowList::Row> next;
    if (line()) {
        const auto &t = *line();
        if (t.id != shown) { shown = t.id; choice.clear(); dragged = 0; }
        choice.keep(order());
        auto *own = player().document();
        if (own != watched) { if (watched) watched->disconnect(this); watched = own; if (own) for (const auto changes : {&PresentationDocument::contentChanged, &PresentationDocument::arrangementChanged}) connect(own, changes, this, &TimelinePage::update); }
        for (qsizetype i = 0; i < t.cues.size(); ++i) {
            const auto &c = t.cues[i];
            double until = std::max(t.end(), c.time + 2);
            for (auto j = i + 1; j < t.cues.size(); ++j) if (t.cues[j].isSlide() == c.isSlide()) { until = t.cues[j].time; break; }
            QString title = model->text.title(c.command, c.position), label;
            QVariant tint;
            if (c.isSlide()) if (const auto *d = own && (own->place(c.command.name) >= 0 || files::same(model->context->workspace()->locate(c.command.text), own->path())) ? own : model->text.document(c.command.text)) {
                const int at = d->place(c.command.name, c.position);
                if (d == own && at >= 0) title = u"Show “%1”, slide %2"_s.arg(TimelineLibrary::nameOf(own->path())).arg(at + 1); // found by its identifier, also after the file was renamed
                label = u"Deleted slide"_s;
                if (at >= 0) { const auto &group = d->sequence()[at].group; label = u"%1 %2"_s.arg(at + 1).arg(group.name()); if (const auto g = group.color()) tint = QColor::fromRgbF(float(g->r), float(g->g), float(g->b)); }
            }
            next.append({c.id.toString(QUuid::WithoutBraces), {c.time, time(c.time), QVariant::fromValue(c.command), title, CommandText::symbol(c.command), c.isSlide(), label.isEmpty() ? title : label, tint, until - c.time, choice.contains(c.id)}});
        }
    }
    rows.setRows(next);
    lookAtSound();
    emit changed();
    emit selectionChanged();
}
QVariantList TimelinePage::presentations(const QString &search) const
{
    QSet<QString> used;
    for (const auto &t : player().library.store.items()) used.insert(t.path);
    const auto *ws = model->context->workspace();
    const auto open = line() ? player().library.file(*line()) : QString();
    const SearchText wanted(search);
    QVariantList l;
    for (const auto &lib : ws->libraries()) for (const auto &p : ws->presentations(lib)) {
        const auto n = TimelineLibrary::nameOf(p);
        if (wanted.matches(n)) l.append(QVariantMap{{u"path"_s, p}, {u"title"_s, n}, {u"library"_s, lib.name}, {u"hasTimeline"_s, used.contains(player().library.key(p))}, {u"isOpen"_s, files::same(p, open)}});
    }
    return l;
}
void TimelinePage::setStart(const QString &text)
{
    if (const auto c = Timecode::parse(text, Timecode::Rate::Video30)) player().edit(u"Timecode start"_s, [&](Timeline &t) { t.timecodeStart = c->time(); }, u"timecode"_s);
}

// MARK: Chosen cues

QString TimelinePage::countText() const
{
    const int n = rows.count();
    return choice.count() > 1 ? u"%1 of %2 chosen"_s.arg(choice.count()).arg(n) : n == 1 ? u"1 cue"_s : u"%1 cues"_s.arg(n);
}
void TimelinePage::setChoice(const CueChoice &c)
{
    if (c == choice) return;
    choice = c;
    auto next = rows.rows();
    for (auto &r : next) r.values.last() = choice.contains(QUuid(r.key));
    rows.setRows(next);
    emit selectionChanged();
}
void TimelinePage::pick(const QString &key, bool adds, bool extends)
{
    const QUuid id(key);
    choose([&](auto &c, const auto &all) { if (adds) c.toggle(id); else if (extends) c.extend(id, all); else c.choose(id); });
}
void TimelinePage::remove()
{
    if (choice.isEmpty()) return;
    // The keys go on with the cue behind the last one that goes, or else with the one before.
    const auto ids = choice.ids();
    const auto all = order();
    auto at = all.size();
    while (!ids.contains(all[at - 1])) --at;
    std::optional<QUuid> next;
    if (at < all.size()) next = all[at]; else while (--at >= 0 && !next) if (!ids.contains(all[at])) next = all[at];
    choose([&](auto &c, const auto &) { if (next) c.choose(*next); else c.clear(); });
    player().remove(ids);
}
void TimelinePage::drag(const QString &id, double by)
{
    if (!line()) return;
    held = QUuid(id);
    if (!choice.contains(held)) choose([&](auto &c, const auto &) { c.choose(held); });
    double first = 1e9;
    for (const auto &c : line()->cues) if (choice.contains(c.id)) first = std::min(first, c.time);
    dragged = std::max(-first, by);
    emit draggedChanged();
}
void TimelinePage::drop()
{
    const double by = std::exchange(dragged, 0);
    held = {};
    player().move(choice.ids(), by);
    emit draggedChanged();
}
void TimelinePage::add(const QVariant &v, double time) { if (const auto c = commandOf(v)) player().add(*c, time); }
void TimelinePage::setCommand(const QString &id, const QVariant &v)
{
    const auto c = commandOf(v);
    if (c) player().changeCue(QUuid(id), u"Change action"_s, [&](TimelineCue &x) { x.command = *c; x.position.reset(); });
}
void TimelinePage::setTime(const QString &id, double time) { player().changeCue(QUuid(id), u"Change time"_s, [&](TimelineCue &x) { x.time = std::max(0.0, time); }, u"time"_s); }
void TimelinePage::playFrom(const QString &id) { if (const auto *c = line() ? line()->cue(QUuid(id)) : nullptr) { player().seek(c->time); player().play(); } }

QString TimelinePage::time(double s)
{
    const auto c = qint64(std::floor(std::max(0.0, s) * 100 + 1e-6));
    const auto two = [](qint64 n) { return u"%1"_s.arg(n, 2, 10, QLatin1Char('0')); };
    return (c >= 360000 ? QString::number(c / 360000) + u':' + two(c / 6000 % 60) : QString::number(c / 6000)) + u':' + two(c / 100 % 60) + u'.' + two(c % 100);
}
std::optional<double> TimelinePage::seconds(const QString &text)
{
    const auto parts = QString(text).replace(u',', u'.').split(u':');
    if (parts.size() > 3) return std::nullopt;
    double v = 0;
    for (const auto &p : parts) {
        bool ok = false;
        const double x = p.trimmed().toDouble(&ok);
        if (!ok || x < 0 || !std::isfinite(x)) return std::nullopt;
        v = v * 60 + x;
    }
    return v < 86400 ? std::optional(v) : std::nullopt;
}

// MARK: Sound

QVariantList TimelinePage::sounds() const
{
    QVariantList l;
    for (const auto &p : model->context->workspace()->media.items()) {
        if (!p.isAudio || p.items.isEmpty()) continue;
        QVariantList items;
        for (const auto &i : p.items) items.append(QVariantMap{{u"id"_s, i.id.toString(QUuid::WithoutBraces)}, {u"name"_s, i.name}});
        l.append(QVariantMap{{u"name"_s, p.name}, {u"items"_s, items}});
    }
    return l;
}
void TimelinePage::useSound(const QString &id)
{
    for (const auto &p : model->context->workspace()->media.items()) for (const auto &i : p.items) if (i.id == QUuid(id)) { useSound(i); return; }
}
void TimelinePage::useFile(const QUrl &file) { const auto p = file.toLocalFile(); useSound(MediaItem(QFileInfo(p).completeBaseName(), p, MediaItem::Kind::Audio)); }
void TimelinePage::useSound(const MediaItem &item)
{
    const auto of = lineID();
    measuring = SoundLook::read(model->context->workspace()->locate(item.path), this, [this, item, of](const std::optional<SoundLook> &look) {
        if (!look || look->seconds <= 0) { model->context->ui()->notices()->post(u"“%1” cannot be read as sound."_s.arg(item.name)); return; }
        if (of != lineID()) return; // another timeline is open by now
        waveOf = item.path;
        wave = look->peaks;
        player().setSound(item, look->seconds);
        emit waveChanged();
    });
}
void TimelinePage::lookAtSound()
{
    const auto path = line() && line()->audio ? line()->audio->path : QString();
    if (path == waveOf) return;
    waveOf = path;
    wave.clear();
    looking.reset();
    emit waveChanged();
    if (path.isEmpty()) return;
    looking = SoundLook::read(model->context->workspace()->locate(path), this, [this](const std::optional<SoundLook> &look) { if (!look) return; wave = look->peaks; emit waveChanged(); });
}

// MARK: Drawing

QString TimeRuler::label(double s, double step)
{
    const auto two = [](qint64 n) { return u"%1"_s.arg(n, 2, 10, QLatin1Char('0')); };
    if (step < 1) { const auto tenths = qint64(std::round(s * 10)); return QString::number(tenths / 600) + u':' + two(tenths / 10 % 60) + u'.' + QString::number(tenths % 10); }
    const auto w = qint64(std::round(s));
    return (w >= 3600 ? QString::number(w / 3600) + u':' + two(w / 60 % 60) : QString::number(w / 60)) + u':' + two(w % 60);
}
void TimeRuler::paint(QPainter *p)
{
    if (perSecond <= 0) return;
    double step = 3600;
    for (const double s : {0.1, 0.5, 1.0, 5.0, 10.0, 30.0, 60.0, 300.0, 600.0, 1800.0}) if (s * perSecond >= 70) { step = s; break; }
    p->setFont(font);
    for (auto i = qint64(std::max(0.0, std::floor(from / step - 1))); ; ++i) {
        const double x = (double(i) * step - from) * perSecond;
        if (x > width()) break;
        p->fillRect(QRectF(x, 16, 1, 8), ink);
        p->setPen(words);
        p->drawText(QRectF(x + 5, 2, 90, 20), Qt::AlignLeft | Qt::AlignVCenter, label(double(i) * step, step));
    }
}
void SoundWave::paint(QPainter *p)
{
    const auto n = source ? source->peaks().size() : 0;
    const double length = source ? source->audioLength() : 0;
    if (!n || length <= 0 || perSecond <= 0) return;
    // Bars keep their place in the sound while it scrolls.
    const double whole = length * perSecond, left = from * perSecond;
    for (double at = std::floor(left / 2) * 2; at < std::min(whole, left + width()); at += 2) {
        if (at < 0) continue;
        const double v = double(source->peaks()[std::min<qsizetype>(n - 1, qsizetype(at / whole * double(n)))]), h = std::max(1.0, v * (height() - 14));
        p->fillRect(QRectF(at - left, (height() - h) / 2, 1.2, h), ink);
    }
}

} // namespace amvon
