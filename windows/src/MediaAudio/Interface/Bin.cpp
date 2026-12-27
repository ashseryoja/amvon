#include "Bin.h"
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
    if (k == Kind::Media) for (const auto s : {&LiveState::mediaChanged, &LiveState::videoInputChanged}) connect(e->context->live(), s, this, &Bin::onAirChanged);
    reload();
}
void Bin::choose(const QUuid &id)
{
    if (id == chosen) return;
    chosen = id; words.clear();
    select({}, {});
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
    if (!q.isEmpty()) all.removeIf([&](const MediaItem &i) { return !i.name.contains(q, Qt::CaseInsensitive); });
    return all;
}
void Bin::reload()
{
    later.stop();
    const auto all = lists();
    if (!chosen.isNull() && !showsInputs() && std::none_of(all.begin(), all.end(), [&](const auto &p) { return p.id == chosen; })) { chosen = {}; picked.clear(); start = {}; emit selectionChanged(); }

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
        rows.append({text(i.id), {QVariant::fromValue(i), i.name, json::name(i.kind), MediaCatalog::brief(problem), MediaCatalog::words(problem), i.isForeground, sign, mediaui::title(i.playback),
            length ? times::left(playingTime(i, *length)) : i.kind == MediaItem::Kind::Audio ? QStringLiteral("–:––") : QString(), info && !info->size.isEmpty() ? QStringLiteral("%1 × %2").arg(int(info->size.width())).arg(int(info->size.height())) : QString(), ++n}});
    }
    itemRows.setRows(rows);
    if (std::any_of(picked.begin(), picked.end(), [&](const auto &i) { return itemRows.indexOf(text(i)) < 0; })) {
        picked.removeIf([&](const auto &i) { return itemRows.indexOf(text(i)) < 0; });
        if (!start.isNull() && itemRows.indexOf(text(start)) < 0) start = {};
        emit selectionChanged();
    }
    emit changed();
}

// MARK: Selection

void Bin::select(const QList<QUuid> &ids, const QUuid &a) { if (ids == picked && a == start) return; picked = ids; start = a; emit selectionChanged(); }
void Bin::click(const QString &key, int modifiers)
{
    const QUuid id(key);
    if (modifiers & Qt::ControlModifier) { auto l = picked; if (!l.removeOne(id)) l.append(id); select(l, id); return; }
    const int a = itemRows.indexOf(anchorKey()), b = itemRows.indexOf(key);
    if (modifiers & Qt::ShiftModifier && a >= 0 && b >= 0) { QList<QUuid> l; for (int i = std::min(a, b); i <= std::max(a, b); ++i) l.append(QUuid(itemRows.keyAt(i))); select(l, start); return; }
    select({id}, id);
    play(key);
}
int Bin::step(int by, bool extends)
{
    if (itemRows.count() == 0) return -1;
    const int at = itemRows.indexOf(anchorKey()), to = at < 0 ? 0 : std::clamp(at + by, 0, itemRows.count() - 1);
    const QUuid id(itemRows.keyAt(to));
    auto l = extends ? picked : QList<QUuid>();
    if (extends) for (int i = std::min(at < 0 ? to : at, to); i <= std::max(at, to); ++i) if (const QUuid x(itemRows.keyAt(i)); !l.contains(x)) l.append(x);
    if (!l.contains(id)) l.append(id);
    select(l, id);
    return to;
}
void Bin::selectAll() { QList<QUuid> l; for (const auto &r : itemRows.rows()) l.append(QUuid(r.key)); select(l, start.isNull() && !l.isEmpty() ? l.first() : start); }
void Bin::play(const QString &key)
{
    const auto *i = engine->library.item(QUuid(key));
    if (!i) return;
    if (kind == Kind::DJ) engine->dj.start(chosen, i->id); else engine->play(MediaItem(*i));
}
void Bin::remove(const QSet<QUuid> &ids)
{
    if (ids.isEmpty()) return;
    auto *store = &engine->context->workspace()->media;
    const auto before = store->items();
    engine->library.remove(ids);
    const QString n = kind == Kind::Media ? counted(ids.size(), QStringLiteral("item"), QStringLiteral("items")) + QStringLiteral(" from the bin") : counted(ids.size(), QStringLiteral("track"), QStringLiteral("tracks"));
    engine->post(QStringLiteral("Removed ") + n + QStringLiteral(". The files stay on disk."), false, QStringLiteral("Undo"), [store, before] { store->set(before); });
}

// MARK: Files

void Bin::want(const QString &key) { if (const auto *i = engine->library.item(QUuid(key))) engine->catalog.want(*i); }
void Bin::look() { QList<MediaItem> l; for (const auto &p : lists()) l += p.items; engine->catalog.refresh(l); }
void Bin::addFiles()
{
    pick::Choice c;
    c.title = kind == Kind::Media ? QStringLiteral("Add files") : QStringLiteral("Add tracks"); c.button = QStringLiteral("Add"); c.many = true;
    if (kind == Kind::Media) { c.patterns = MediaLibrary::patterns(std::nullopt); c.kinds = QStringLiteral("Pictures, videos and sounds"); }
    else { c.patterns = MediaLibrary::patterns(MediaItem::Kind::Audio); c.kinds = QStringLiteral("Sounds"); }
    pick::open(c, [e = QPointer(engine), id = currentID()](const QStringList &l) { if (e) e->add(l, id); });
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
void Bin::copy() const { if (!start.isNull()) if (auto m = carry(start)) QGuiApplication::clipboard()->setMimeData(m.release()); }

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
    dragged.clear(); draggedPlaylist = p->id;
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
    const QUuid list = showsInputs() ? MediaPlaylist::inputsID() : home ? home->id : currentID();
    if (what == u"items") {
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
bool Bin::dropOn(const QString &playlist, const QString &what, const QList<QUrl> &urls)
{
    const QUuid id(playlist);
    if (id.isNull()) return false;
    if (what == u"playlist") { engine->library.movePlaylist(draggedPlaylist, id); return true; }
    if (what == u"items") { engine->library.move(QSet<QUuid>(dragged.begin(), dragged.end()), id); return true; }
    QStringList l;
    for (const auto &u : urls) if (u.isLocalFile()) l.append(files::standard(u.toLocalFile()));
    if (l.isEmpty()) return false;
    engine->add(l, id);
    return true;
}
void Bin::toggleFolder(const QString &name) { if (!closed.remove(name)) closed.insert(name); reload(); }
QUuid Bin::addPlaylist(const QString &name)
{
    const auto *p = current();
    const auto id = engine->library.addPlaylist(name, kind == Kind::Audio, kind == Kind::Media && p ? p->folder : std::nullopt);
    choose(id);
    return id;
}

} // namespace amvon::mediaui
