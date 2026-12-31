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
        if (t.id != shown) { shown = t.id; selected.clear(); dragged = 0; }
        selected.removeIf([&](const QUuid &id) { return !t.cue(id); });
        auto *own = player().document();
        if (own != watched) { if (watched) watched->disconnect(this); watched = own; if (own) connect(own, &PresentationDocument::contentChanged, this, &TimelinePage::update); }
        for (qsizetype i = 0; i < t.cues.size(); ++i) {
            const auto &c = t.cues[i];
            double until = t.end();
            for (auto j = i + 1; j < t.cues.size(); ++j) if (t.cues[j].isSlide() == c.isSlide()) { until = t.cues[j].time; break; }
            const auto title = model->text.title(c.command);
            QString label = title;
            QVariant tint;
            if (c.isSlide()) if (const auto *d = own && files::same(model->context->workspace()->locate(c.command.text), own->path()) ? own : model->text.document(c.command.text)) {
                const auto &seq = d->sequence();
                qsizetype at = c.position && *c.position >= 0 && *c.position < seq.size() && sameID(seq[*c.position].cue.id(), c.command.name) ? *c.position : -1;
                for (qsizetype k = 0; at < 0 && k < seq.size(); ++k) if (sameID(seq[k].cue.id(), c.command.name)) at = k;
                label = at < 0 ? u"Deleted slide"_s : u"%1 %2"_s.arg(at + 1).arg(seq[at].group.name());
                if (at >= 0) if (const auto g = seq[at].group.color()) tint = QColor::fromRgbF(float(g->r), float(g->g), float(g->b));
            }
            next.append({c.id.toString(QUuid::WithoutBraces), {c.time, time(c.time), QVariant::fromValue(c.command), title, CommandText::symbol(c.command), c.isSlide(), label, tint, until - c.time, selected.contains(c.id)}});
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
bool TimelinePage::setStart(const QString &text)
{
    const auto c = Timecode::parse(text, Timecode::Rate::Video30);
    if (c) player().edit(u"Timecode start"_s, [&](Timeline &t) { t.timecodeStart = c->time(); });
    return c.has_value();
}

// MARK: Chosen cues

QString TimelinePage::countText() const
{
    const int n = rows.count();
    return selected.size() > 1 ? u"%1 of %2 chosen"_s.arg(selected.size()).arg(n) : n == 1 ? u"1 cue"_s : u"%1 cues"_s.arg(n);
}
void TimelinePage::setSelected(const QSet<QUuid> &s)
{
    if (s == selected) return;
    selected = s;
    auto next = rows.rows();
    for (auto &r : next) r.values.last() = s.contains(QUuid(r.key));
    rows.setRows(next);
    emit selectionChanged();
}
void TimelinePage::pick(const QString &key, bool adds, bool extends)
{
    if (!line()) return;
    const QUuid id(key);
    const auto &cues = line()->cues;
    auto s = selected;
    const auto index = [&](auto is) { return std::find_if(cues.begin(), cues.end(), is) - cues.begin(); };
    const auto a = index([&](const auto &c) { return selected.contains(c.id); }), b = index([&](const auto &c) { return c.id == id; });
    if (adds) { if (!s.remove(id)) s.insert(id); }
    else if (extends && a < cues.size() && b < cues.size()) for (auto i = std::min(a, b); i <= std::max(a, b); ++i) s.insert(cues[i].id);
    else s = {id};
    setSelected(s);
}
void TimelinePage::step(int by)
{
    if (!line() || line()->cues.isEmpty()) return;
    const auto &cues = line()->cues;
    qsizetype first = -1, last = -1;
    for (qsizetype i = 0; i < cues.size(); ++i) if (selected.contains(cues[i].id)) { if (first < 0) first = i; last = i; }
    const auto from = by > 0 ? last : first < 0 ? cues.size() : first;
    setSelected({cues[std::clamp<qsizetype>(from + by, 0, cues.size() - 1)].id});
}
void TimelinePage::remove()
{
    const auto s = selected;
    if (s.isEmpty()) return;
    setSelected({});
    player().edit(u"Delete"_s, [&](Timeline &t) { t.cues.removeIf([&](const auto &c) { return s.contains(c.id); }); });
}
void TimelinePage::drag(const QString &id, double by)
{
    if (!line()) return;
    if (!selected.contains(QUuid(id))) setSelected({QUuid(id)});
    double first = 1e9;
    for (const auto &c : line()->cues) if (selected.contains(c.id)) first = std::min(first, c.time);
    dragged = std::max(-first, by);
    emit draggedChanged();
}
void TimelinePage::drop()
{
    const double by = std::exchange(dragged, 0);
    if (by != 0) player().edit(u"Move"_s, [&](Timeline &t) { for (auto &c : t.cues) if (selected.contains(c.id)) c.time = std::max(0.0, c.time + by); });
    emit draggedChanged();
}
void TimelinePage::add(const QVariant &v)
{
    const auto c = commandOf(v);
    if (!c) return;
    TimelineCue cue;
    cue.time = position();
    cue.command = *c;
    player().edit(u"Add cue"_s, [&](Timeline &t) { t.cues.append(cue); });
}
void TimelinePage::setCommand(const QString &id, const QVariant &v)
{
    const auto c = commandOf(v);
    if (c) player().edit(u"Change action"_s, [&](Timeline &t) { for (auto &x : t.cues) if (x.id == QUuid(id)) { x.command = *c; x.position.reset(); } });
}
bool TimelinePage::setTime(const QString &id, const QString &text)
{
    const auto s = seconds(text);
    const auto *old = line() ? line()->cue(QUuid(id)) : nullptr;
    if (!s || !old) return false;
    if (text != time(old->time)) player().edit(u"Change time"_s, [&](Timeline &t) { for (auto &x : t.cues) if (x.id == QUuid(id)) x.time = *s; });
    return true;
}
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
    auto a = item;
    a.id = QUuid::createUuid();
    a.inPoint = 0;
    a.outPoint.reset();
    a.playback = PlaybackMode::Stop;
    const auto of = lineID();
    measuring = SoundLook::read(model->context->workspace()->locate(a.path), this, [this, a, of](const std::optional<SoundLook> &look) {
        if (!look || look->seconds <= 0) { emit problem(u"“%1” cannot be read as sound."_s.arg(a.name)); return; }
        if (of != lineID()) return; // another timeline is open by now
        waveOf = a.path;
        wave = look->peaks;
        player().edit(u"Add sound"_s, [&](Timeline &t) { t.audio = a; t.audioLength = look->seconds; });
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
