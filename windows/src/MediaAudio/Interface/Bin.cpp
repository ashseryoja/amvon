#include "Bin.h"
#include "Core/Words.h"
#include "Core/MediaFiles.h"
#include <QClipboard>
#include <QDrag>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QMimeData>
#include <QPainter>
#include <QQuickWindow>

namespace amvon::mediaui {

namespace { constexpr auto playlistType = "application/x-amvon-media-playlist"; }

Bin::Bin(MediaEngine *e, Kind k) : kind(k), engine(e),
    placeRows({"kind", "name", "symbol", "detail", "folder", "isOpen", "isRepeating"}),
    itemRows({"item", "name", "type", "brief", "problem", "isForeground", "sign", "signTitle", "length", "size", "number"})
{
    // Many files may be read in one go: the list is written again once.
    later.setSingleShot(true); later.setInterval(30);
    connect(&later, &QTimer::timeout, this, &Bin::reload);
    connect(&e->context->workspace()->media, &StoreBase::changed, this, &Bin::reload);
    connect(&e->catalog, &MediaCatalog::changed, this, [this] { if (!later.isActive()) later.start(); });
    const auto &s = e->settings.value();
    if (k == Kind::Media) {
        for (const auto on : {&LiveState::mediaChanged, &LiveState::videoInputChanged}) connect(e->context->live(), on, this, &Bin::onAirChanged);
        chosen = s.mediaList.value_or(QUuid()); closed = s.closedFolders;
        connect(&e->settings, &SettingsBox::changed, this, [this] { if (const auto &now = engine->settings.value().closedFolders; now != closed) { closed = now; reload(); } });
    } else if (k == Kind::Audio) chosen = s.audioList.value_or(QUuid());
    reload();
}
void Bin::choose(const QUuid &id)
{
    if (id == chosen) return;
    chosen = id; words.clear();
    clearSelection();
    if (kind != Kind::DJ) engine->settings.edit([this](MediaSettings &s) { (kind == Kind::Media ? s.mediaList : s.audioList) = chosen.isNull() ? std::nullopt : std::optional(chosen); });
    reload();
}
const MediaPlaylist *Bin::current() const
{
    const MediaPlaylist *first = nullptr;
    for (const auto &p : engine->library.all()) {
        if (p.id == MediaPlaylist::inputsID() || (kind == Kind::DJ) != p.dj.has_value() || (kind != Kind::DJ && p.isAudio != (kind == Kind::Audio))) continue;
        if (p.id == chosen) return &p;
        if (!first) first = &p;
    }
    // Sound has no "everything": tracks are played in the order of a playlist.
    return kind == Kind::Audio ? first : nullptr;
}
QString Bin::title() const
{
    if (showsInputs()) return QStringLiteral("Video inputs");
    const auto *p = current();
    return p ? p->name : kind == Kind::Media ? QStringLiteral("All media") : QStringLiteral("Audio");
}
QStringList Bin::onAir() const
{
    QStringList r;
    const auto *live = engine->context->live();
    if (live->media()) r.append(text(live->media()->item.id));
    if (live->videoInput()) r.append(text(*live->videoInput()));
    return r;
}
QList<MediaItem> Bin::shown() const
{
    QList<MediaItem> all;
    if (showsInputs()) all = engine->library.inputs();
    else if (const auto *p = current()) all = p->items;
    else if (kind == Kind::Media) for (const auto &p : lists()) all += p.items;
    const QString q = words.trimmed();
    if (const SearchText wanted(q); !wanted.isEmpty()) all.removeIf([&](const MediaItem &i) { return !wanted.matches(i.name); });
    return all;
}
void Bin::reload()
{
    later.stop();
    const auto all = lists();
    if (!chosen.isNull() && !showsInputs() && std::none_of(all.begin(), all.end(), [&](const auto &p) { return p.id == chosen; })) { chosen = {}; clearSelection(); }

    QList<RowList::Row> rows;
    const auto place = [&](const MediaPlaylist &p) { rows.append({text(p.id), {QStringLiteral("list"), p.name, QString(), QString::number(p.items.size()), p.folder.value_or(QString()), true, p.repeats == true}}); };
    if (kind == Kind::Media) {
        rows.append({QString(), {QStringLiteral("all"), QStringLiteral("All media"), QStringLiteral("square.grid.2x2"), QString(), QString(), true, false}});
        rows.append({text(MediaPlaylist::inputsID()), {QStringLiteral("inputs"), QStringLiteral("Video inputs"), QStringLiteral("video"), QString(), QString(), true, false}});
    }
    for (const auto &p : all) if (!p.folder) place(p);
    for (const auto &f : foldersOf(all)) {
        const bool isOpen = !closed.contains(f);
        rows.append({QStringLiteral("folder:") + f, {QStringLiteral("folder"), f, QString(), QString(), QString(), isOpen, false}});
        if (isOpen) for (const auto &p : all) if (p.folder == f) place(p);
    }
    placeRows.setRows(rows);

    rows.clear();
    lost = 0;
    for (const auto &p : all) for (const auto &i : p.items) if (engine->catalog.isMissing(i)) ++lost;
    int n = 0;
    for (const auto &i : shown()) {
        const auto *info = engine->catalog.info(i);
        const auto problem = info ? info->problem : MediaCatalog::Problem::None;
        const auto length = info ? info->duration : std::nullopt;
        // On a video every way of ending is worth a sign, on a track only what is not the usual, on a picture only that another one follows.
        const bool hasSign = i.kind == MediaItem::Kind::Video || (i.kind == MediaItem::Kind::Audio ? kind == Kind::Audio && i.playback != PlaybackMode::Next : i.kind == MediaItem::Kind::Image && i.playback == PlaybackMode::Next);
        const QString sign = !hasSign ? QString() : i.kind == MediaItem::Kind::Audio && i.playback == PlaybackMode::Loop ? QStringLiteral("repeat.1") : mediaui::symbol(i.playback);
        rows.append({text(i.id), {QVariant::fromValue(i), i.name, json::name(i.kind), MediaCatalog::brief(problem), MediaCatalog::words(problem), i.isForeground, sign, endOf(i),
            length ? times::left(playingTime(i, *length)) : i.kind == MediaItem::Kind::Audio ? QStringLiteral("–:––") : QString(), info && !info->size.isEmpty() ? QStringLiteral("%1 × %2").arg(int(info->size.width())).arg(int(info->size.height())) : QString(), ++n}});
    }
    itemRows.setRows(rows);
    if (std::any_of(picked.begin(), picked.end(), [&](const auto &i) { return itemRows.indexOf(text(i)) < 0; })) {
        picked.removeIf([&](const auto &i) { return itemRows.indexOf(text(i)) < 0; });
        if (itemRows.indexOf(text(start)) < 0) start = {};
        if (itemRows.indexOf(text(head)) < 0) head = {};
        emit selectionChanged();
    }
    emit changed();
}

// MARK: Selection

void Bin::select(const QList<QUuid> &ids, const QUuid &anchor, const QUuid &reached)
{
    if (!ids.isEmpty()) used = ++uses;
    if (ids == picked && anchor == start && reached == head) return;
    picked = ids; start = anchor; head = reached;
    emit selectionChanged();
}
bool Bin::extend(const QUuid &to)
{
    const int a = itemRows.indexOf(text(start)), b = itemRows.indexOf(text(to));
    if (a < 0 || b < 0) return false;
    QList<QUuid> l;
    for (int i = std::min(a, b); i <= std::max(a, b); ++i) l.append(QUuid(itemRows.keyAt(i)));
    select(l, start, to);
    return true;
}
void Bin::click(const QString &key, int modifiers)
{
    const QUuid id(key);
    if (modifiers & Qt::ControlModifier) { auto l = picked; if (!l.removeOne(id)) l.append(id); select(l, id, id); return; }
    // Without a beginning it is one: nobody who holds Shift wants to play.
    if (modifiers & Qt::ShiftModifier) { if (!extend(id)) select({id}, id, id); return; }
    select({id}, id, id);
    play(key);
}
int Bin::step(int by, bool extends)
{
    const int n = itemRows.count();
    if (n == 0) return -1;
    const int at = itemRows.indexOf(reachedKey());
    int to = at < 0 ? 0 : at + by;
    // From the row before the last one the way down leads to the last item, even if nothing stands right below.
    if (to >= n) to = by >= n || at / by < (n - 1) / by ? n - 1 : at;
    else if (to < 0) to = -by >= n ? 0 : at;
    const QUuid id(itemRows.keyAt(to));
    if (!extends || !extend(id)) select({id}, id, id);
    return to;
}
void Bin::selectAll()
{
    QList<QUuid> l;
    for (const auto &r : itemRows.rows()) l.append(QUuid(r.key));
    if (!l.isEmpty()) select(l, l.first(), l.last());
}
void Bin::play(const QString &key)
{
    const auto *i = engine->library.item(QUuid(key));
    if (!i) return;
    if (kind == Kind::DJ) engine->dj.start(chosen, i->id); else engine->play(MediaItem(*i));
}
void Bin::removeSelection()
{
    if (picked.isEmpty()) return;
    const QSet<QUuid> gone(picked.begin(), picked.end());
    const auto &all = itemRows.rows();
    const auto isGone = [&](qsizetype i) { return gone.contains(QUuid(all[i].key)); };
    qsizetype last = all.size() - 1;
    while (last >= 0 && !isGone(last)) --last;
    qsizetype near_ = last + 1;
    if (near_ >= all.size()) for (near_ = last; near_ >= 0 && isGone(near_);) --near_;
    const QUuid next = near_ >= 0 ? QUuid(all[near_].key) : QUuid();
    engine->remove(gone);
    if (next.isNull()) clearSelection(); else select({next}, next, next);
}

// MARK: Files

void Bin::want(const QString &key) { if (const auto *i = engine->library.item(QUuid(key))) engine->catalog.want(*i); }
void Bin::look() { QList<MediaItem> l; for (const auto &p : lists()) l += p.items; engine->catalog.refresh(l); }
void Bin::addFiles()
{
    const auto c = kind == Kind::Media ? mediafiles::choice(QStringLiteral("Add files"), QStringLiteral("Add"), mediafiles::all, true) : mediafiles::choice(QStringLiteral("Add tracks"), QStringLiteral("Add"), {MediaItem::Kind::Audio}, true);
    desktop::choose(c, [e = QPointer(engine), id = currentID()](const QStringList &l) { if (e) e->add(l, id); });
}
bool Bin::paste()
{
    const auto *m = QGuiApplication::clipboard()->mimeData();
    if (!m || showsInputs()) return false;
    QStringList l;
    for (const auto &u : m->urls()) if (u.isLocalFile()) l.append(files::standard(u.toLocalFile()));
    if (l.isEmpty()) return false;
    engine->add(l, currentID());
    return true;
}
std::unique_ptr<QMimeData> Bin::carry(const QUuid &id) const
{
    const auto *i = engine->library.item(id);
    if (!i) return nullptr;
    auto m = std::make_unique<QMimeData>();
    m->setData(QLatin1String(DragKind::mediaItem), QJsonDocument(json::write(*i).toObject()).toJson(QJsonDocument::Compact));
    // Other programs, File Explorer among them, get the files.
    QList<QUrl> urls;
    for (const auto &r : itemRows.rows()) if (const QUuid x(r.key); targets(id).contains(x)) if (const auto *k = engine->library.item(x)) if (const auto p = engine->catalog.path(*k); p && k->kind != MediaItem::Kind::Input) urls.append(QUrl::fromLocalFile(*p));
    if (!urls.isEmpty()) m->setUrls(urls);
    return m;
}
void Bin::copy() const { if (!head.isNull()) if (auto m = carry(head)) QGuiApplication::clipboard()->setMimeData(m.release()); }

namespace {
void startDrag(QQuickItem *from, std::unique_ptr<QMimeData> data, const QString &words)
{
    if (!from || !data || !from->window()) return;
    // The system takes the mouse now; the area below would wait for its release for ever.
    if (auto *grabber = from->window()->mouseGrabberItem()) grabber->ungrabMouse();
    const qreal scale = from->window()->devicePixelRatio();
    const QFont f(QGuiApplication::font().family(), 10);
    const QFontMetrics m(f);
    const QString shown = m.elidedText(words, Qt::ElideMiddle, 200);
    const QSize size(m.horizontalAdvance(shown) + 24, 28);
    QPixmap p(size * scale);
    p.setDevicePixelRatio(scale); p.fill(Qt::transparent);
    QPainter g(&p);
    g.setRenderHint(QPainter::Antialiasing);
    g.setPen(Qt::NoPen); g.setBrush(QColor(38, 38, 38, 235));
    g.drawRoundedRect(QRect(QPoint(), size), 8, 8);
    g.setPen(Qt::white); g.setFont(f);
    g.drawText(QRect(QPoint(), size), Qt::AlignCenter, shown);
    g.end();
    auto *d = new QDrag(from);
    d->setMimeData(data.release()); d->setPixmap(p); d->setHotSpot({10, 14});
    // Another program that is told "move" would delete the file of the user.
    d->exec(Qt::CopyAction, Qt::CopyAction);
}
}
void Bin::drag(const QString &key, QQuickItem *from)
{
    const QUuid id(key);
    const auto chosenOnes = targets(id);
    dragged.clear(); draggedPlaylist = {};
    for (const auto &r : itemRows.rows()) if (const QUuid x(r.key); chosenOnes.contains(x)) dragged.append(x);
    const auto *i = engine->library.item(id);
    if (!i) return;
    startDrag(from, carry(id), dragged.size() > 1 ? counted(dragged.size(), QStringLiteral("file"), QStringLiteral("files")) : i->name);
    dragged.clear();
}
void Bin::dragPlaylist(const QString &id, QQuickItem *from)
{
    const auto *p = engine->library.playlist(QUuid(id));
    if (!p) return;
    setDragged({}, p->id);
    auto m = std::make_unique<QMimeData>();
    m->setData(QLatin1String(playlistType), id.toLatin1());
    startDrag(from, std::move(m), p->name);
    draggedPlaylist = {};
}
QString Bin::accepts(const QStringList &formats) const
{
    if (formats.contains(QLatin1String(DragKind::mediaItem))) return dragged.isEmpty() ? QString() : QStringLiteral("items");
    if (formats.contains(QLatin1String(playlistType))) return draggedPlaylist.isNull() ? QString() : QStringLiteral("playlist");
    return formats.contains(QStringLiteral("text/uri-list")) ? QStringLiteral("files") : QString();
}
bool Bin::drop(const QString &what, const QList<QUrl> &urls, const QString &before)
{
    const QUuid front(before);
    const auto *home = showsInputs() || front.isNull() ? nullptr : engine->library.playlistOf(front);
    QUuid list = showsInputs() ? MediaPlaylist::inputsID() : home ? home->id : currentID();
    if (what == u"items") {
        // Behind the last one of all media is behind the last one of its playlist.
        if (list.isNull() && itemRows.count() > 0) if (const auto *last = engine->library.playlistOf(QUuid(itemRows.keyAt(itemRows.count() - 1)))) list = last->id;
        if (list.isNull() || dragged.isEmpty()) return false;
        engine->library.move(QSet<QUuid>(dragged.begin(), dragged.end()), list, front);
        return true;
    }
    QStringList l;
    for (const auto &u : urls) if (u.isLocalFile()) l.append(files::standard(u.toLocalFile()));
    if (l.isEmpty()) return false;
    engine->add(l, showsInputs() ? QUuid() : list, front);
    return true;
}
bool Bin::dropOn(const QString &playlist, const QString &what, const QList<QUrl> &urls, bool after)
{
    const QUuid id(playlist);
    const auto *p = engine->library.playlist(id);
    if (!p) return false;
    if (what == u"playlist") {
        // Its neighbours are the ones that are shown together with it.
        const auto folder = p->folder;
        QUuid before = id;
        if (after) {
            before = {};
            bool passed = false;
            for (const auto &x : lists()) { if (passed && x.folder == folder) { before = x.id; break; } passed |= x.id == id; }
        }
        engine->library.movePlaylist(draggedPlaylist, before, folder);
        return true;
    }
    if (what == u"items") { engine->library.move(QSet<QUuid>(dragged.begin(), dragged.end()), id); return true; }
    QStringList l;
    for (const auto &u : urls) if (u.isLocalFile()) l.append(files::standard(u.toLocalFile()));
    if (l.isEmpty()) return false;
    engine->add(l, id);
    return true;
}
void Bin::toggleFolder(const QString &name) { engine->settings.edit([&](MediaSettings &s) { if (!s.closedFolders.removeOne(name)) s.closedFolders.append(name); }); }
QUuid Bin::addPlaylist(const QString &name)
{
    const auto *p = current();
    const auto id = engine->library.addPlaylist(name, kind == Kind::Audio, kind == Kind::Media && p ? p->folder : std::nullopt);
    choose(id);
    return id;
}

} // namespace amvon::mediaui
