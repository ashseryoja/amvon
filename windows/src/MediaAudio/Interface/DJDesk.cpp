#include "DJDesk.h"
#include "MediaAudio/Library/QLabFile.h"
#include <QThreadPool>

namespace amvon::mediaui {

namespace {
QVariant plain(const std::optional<KeyShortcut> &s) { return s && s->isValid() ? s->toJson().toVariant() : QVariant(); }
std::optional<KeyShortcut> shortcut(const QVariant &v) { KeyShortcut s; return s.fromJson(QJsonValue::fromVariant(v)) && s.isValid() ? std::optional(s) : std::nullopt; }
}

DJDesk::DJDesk(MediaEngine *e) : engine(e), keys(e), bin(e, Bin::Kind::DJ), padRows({"name", "symbol", "state_", "detail", "lost", "shortcut", "hint", "says"})
{
    define();
    connect(&e->context->workspace()->media, &StoreBase::changed, this, &DJDesk::reload);
    connect(&e->catalog, &MediaCatalog::changed, this, &DJDesk::reload);
    connect(&e->settings, &SettingsBox::changed, this, &DJDesk::changed);
    connect(&e->dj, &DJ::changed, this, [this] { reload(); emit playingChanged(); });
    reload();
}
void DJDesk::define()
{
    static const DJRules none;
    const auto r = [this]() -> const DJRules & { const auto *p = playlist(); return p && p->dj ? *p->dj : none; };
    const auto edit = [this](const std::function<void(DJRules &)> &f) { change([&](MediaPlaylist &p) { if (p.dj) f(*p.dj); }); };
    const auto number = [&](const char *n, double DJRules::*k, double from, double to) { rules.put(QString::fromLatin1(n), [r, k] { return r().*k; }, [=](const QVariant &v) { const double x = v.toDouble(); if (std::isfinite(x)) edit([&](DJRules &d) { d.*k = std::clamp(x, from, to); }); }); };
    put<DJRules::Ending>(rules, QStringLiteral("ending"), [r] { return r().ending; }, [edit](DJRules::Ending v) { edit([v](DJRules &d) { d.ending = v; }); });
    put<DJRules::Again>(rules, QStringLiteral("again"), [r] { return r().again; }, [edit](DJRules::Again v) { edit([v](DJRules &d) { d.again = v; }); });
    number("fade", &DJRules::fade, 0, 30); number("crossfade", &DJRules::crossfade, 0, 30); number("volume", &DJRules::volume, 0, 1);
    rules.put(QStringLiteral("resumes"), [r] { return r().resumes; }, [edit](const QVariant &v) { edit([&](DJRules &d) { d.resumes = v.toBool(); }); });
    rules.put(QStringLiteral("isShort"), [r] { return r().longest.has_value(); }, [edit](const QVariant &v) { edit([&](DJRules &d) { d.longest = v.toBool() ? std::optional(20.0) : std::nullopt; }); });
    rules.put(QStringLiteral("longest"), [r] { return r().longest.value_or(20); }, [edit](const QVariant &v) { edit([&](DJRules &d) { d.longest = std::clamp(v.toDouble(), 1.0, 3600.0); }); });
    rules.put(QStringLiteral("shortcut"), [r] { return plain(r().shortcut); }, [edit](const QVariant &v) { edit([&](DJRules &d) { d.shortcut = shortcut(v); }); });
    const auto flag = [&](const char *n, std::optional<bool> MediaPlaylist::*k) { rules.put(QString::fromLatin1(n), [this, k] { const auto *p = playlist(); return p && p->*k == true; }, [this, k](const QVariant &v) { change([&](MediaPlaylist &p) { p.*k = v.toBool() ? std::optional(true) : std::nullopt; }); }); };
    flag("shuffles", &MediaPlaylist::shuffles); flag("repeats", &MediaPlaylist::repeats);
}
void DJDesk::reload()
{
    const auto all = engine->library.djPlaylists();
    if (!shown.isNull() && std::none_of(all.begin(), all.end(), [&](const auto &p) { return p.id == shown; })) { shown = {}; rulesOpen = false; bin.choose({}); emit openChanged(); }
    QList<RowList::Row> rows;
    const auto &held = engine->dj.held();
    for (const auto &p : all) {
        const auto &r = *p.dj;
        const bool on = engine->dj.current() == p.id, waits = held && held->playlist == p.id;
        const int lost = int(std::count_if(p.items.begin(), p.items.end(), [&](const auto &i) { const auto *x = engine->catalog.info(i); return x && x->problem != MediaCatalog::Problem::None; }));
        const QString detail = waits ? QStringLiteral("Goes on from ") + times::passed(held->playback->position() - held->playback->item().inPoint) : p.items.isEmpty() ? QStringLiteral("No tracks yet") : counted(p.items.size(), QStringLiteral("track"), QStringLiteral("tracks")) + (p.shuffles == true && p.items.size() > 1 ? QStringLiteral(", at random") : QString());
        const QString hint = on ? r.again == DJRules::Again::Another ? QStringLiteral("Play another track") : r.ending == DJRules::Ending::Back ? QStringLiteral("Bring back the music before") : QStringLiteral("Fade out")
            : waits ? QStringLiteral("Go on with “%1” now").arg(p.name) : QStringLiteral("Play “%1”").arg(p.name);
        rows.append({text(p.id), {p.name, waits ? QStringLiteral("pause") : mediaui::symbol(r.ending), on ? QStringLiteral("on") : waits ? QStringLiteral("waits") : QString(), detail,
            lost ? counted(lost, QStringLiteral("file was"), QStringLiteral("files were")) + QStringLiteral(" not found") : QString(), r.shortcut ? r.shortcut->title() : QString(), hint, on ? QStringLiteral("Playing") : waits ? QStringLiteral("Waiting") : QString()}});
    }
    padRows.setRows(rows);
    rules.refresh();
    emit changed();
}
QVariantList DJDesk::endings()
{
    QVariantList r;
    for (const auto e : {DJRules::Ending::Next, DJRules::Ending::Back, DJRules::Ending::Stop}) r.append(QVariantMap{{QStringLiteral("value"), json::name(e)}, {QStringLiteral("title"), mediaui::title(e)}, {QStringLiteral("symbol"), mediaui::symbol(e)}, {QStringLiteral("use"), use(e)}, {QStringLiteral("explanation"), explanation(e)}});
    return r;
}
/// After the background music, an entrance is what is usually missing.
QString DJDesk::suggested() const
{
    bool next = false, back = false;
    for (const auto &p : engine->library.djPlaylists()) { next = next || p.dj->ending == DJRules::Ending::Next; back = back || p.dj->ending == DJRules::Ending::Back; }
    return json::name(next && !back ? DJRules::Ending::Back : DJRules::Ending::Next);
}
QVariantList DJDesk::shortcuts() const
{
    QVariantList r;
    const auto row = [&](const QString &id, const QString &t, const std::optional<KeyShortcut> &s, bool isAction) { r.append(QVariantMap{{QStringLiteral("id"), id}, {QStringLiteral("title"), t}, {QStringLiteral("value"), plain(s)}, {QStringLiteral("isAction"), isAction}}); };
    for (const auto &p : engine->library.djPlaylists()) row(text(p.id), p.name, p.dj->shortcut, false);
    for (const auto a : DJKeys::actions()) row(DJKeys::key(a), DJKeys::title(a), keys.shortcut(a), true);
    return r;
}
QString DJDesk::user(const QVariant &v, const QString &except) const { const auto s = shortcut(v); return s ? keys.user(*s, except) : QString(); }
void DJDesk::setShortcut(const QString &id, const QVariant &v)
{
    for (const auto a : DJKeys::actions()) if (DJKeys::key(a) == id) { keys.setShortcut(a, shortcut(v)); emit changed(); return; }
    engine->library.changePlaylist(QUuid(id), [s = shortcut(v)](MediaPlaylist &p) { if (p.dj) p.dj->shortcut = s; });
}

// MARK: Playlists

void DJDesk::showPlaylist(const QUuid &id) { shown = id; rulesOpen = false; bin.choose(id); rules.refresh(); emit changed(); emit openChanged(); }
QUuid DJDesk::add(const QString &name, DJRules::Ending ending)
{
    DJRules r;
    r.ending = ending; r.shortcut = keys.free();
    const QString n = name.trimmed();
    return engine->library.addDJ(n.isEmpty() ? use(ending) : n, r);
}
void DJDesk::rename(const QString &name) { if (const QString n = name.trimmed(); !n.isEmpty()) change([&](MediaPlaylist &p) { p.name = n; }, QStringLiteral("Rename playlist")); }
MenuRow DJDesk::deleting(const QUuid &id)
{
    const auto *p = engine->library.playlist(id);
    return MenuRow::question(QStringLiteral("Delete…"), QStringLiteral("Delete the playlist “%1”?").arg(p ? p->name : QString()), QStringLiteral("The files stay on disk."), QStringLiteral("Delete playlist"), [e = engine, id] { e->removePlaylist(id); }).with(QStringLiteral("trash"));
}
void DJDesk::pickQLab()
{
    desktop::Choice c;
    c.title = QStringLiteral("Choose a QLab workspace. It is only read, and the music stays where it is."); c.button = QStringLiteral("Import"); c.endings = qlab::endings(); c.kinds = QStringLiteral("QLab workspaces");
    desktop::choose(c, [self = QPointer(this)](const QStringList &l) { if (self) self->importQLab(l.first()); });
}
/// Brings in the playlists of a QLab workspace. Each gets a key of its own when it had none.
void DJDesk::importQLab(const QString &path)
{
    auto *w = engine->context->workspace();
    const QString folder = w->copiesMedia() ? w->mediaPath() : QString();
    QThreadPool::globalInstance()->start([self = QPointer(this), path, folder] {
        auto r = qlab::read(path);
        if (!folder.isEmpty()) for (auto &p : r.playlists) for (auto &i : p.items) if (const auto to = Workspace::copy(i.path, folder)) i.path = *to;
        QMetaObject::invokeMethod(qApp, [self, r] {
            if (!self) return;
            if (!r.error.isEmpty()) { self->engine->post(r.error); return; }
            qsizetype n = 0;
            // One import is one step of undo.
            self->engine->context->undo()->step([&] {
                for (const auto &p : r.playlists) {
                    auto rules = p.rules;
                    if (rules.shortcut && !self->keys.user(*rules.shortcut).isEmpty()) rules.shortcut.reset();
                    if (!rules.shortcut) rules.shortcut = self->keys.free();
                    self->engine->library.addDJ(p.name, rules, p.shuffles, p.repeats, p.items);
                    n += p.items.size();
                }
            });
            self->showPlaylist({});
            self->engine->post(QStringLiteral("Added %1 with %2 from QLab.").arg(counted(r.playlists.size(), QStringLiteral("playlist"), QStringLiteral("playlists")), counted(n, QStringLiteral("track"), QStringLiteral("tracks"))), false);
        });
    });
}

MenuRows DJDesk::menu(const QString &name, const QUuid &id)
{
    auto *lib = &engine->library;
    if (name == u"djAdd") return {MenuRow(QStringLiteral("New playlist…"), [this] { emit newPlaylist(); }), MenuRow(QStringLiteral("Import from QLab…"), [this] { pickQLab(); })};
    if (name == u"djPad") {
        const bool on = engine->dj.current() == id;
        return {MenuRow(on ? QStringLiteral("Play another track") : QStringLiteral("Play"), [this, id] { engine->context->commands()->run(Command::playlist(id, Command::PlaylistCommand::Play)); }).with(QStringLiteral("play")),
            MenuRow(QStringLiteral("Open"), [this, id] { showPlaylist(id); }), MenuRow(QStringLiteral("Rules…"), [this, id] { showPlaylist(id); setShowsRules(true); }).with(QStringLiteral("slider.horizontal.3")),
            MenuRow::line(), deleting(id)};
    }
    if (name == u"djDelete") return {deleting(id)};
    if (name == u"djTracks") {
        MenuRows from;
        for (const auto &p : lib->playlists(true)) if (!p.items.isEmpty()) from << MenuRow(QStringLiteral("%1 (%2)").arg(p.name).arg(p.items.size()), [this, items = p.items] { auto l = items; for (auto &i : l) i.id = QUuid::createUuid(); change([&](MediaPlaylist &x) { x.items += l; }, QStringLiteral("Copy tracks")); });
        MenuRows l{MenuRow(QStringLiteral("Add files…"), [this] { bin.addFiles(); })};
        if (!from.isEmpty()) l << MenuRow::menu(QStringLiteral("Copy from Audio"), from);
        return l;
    }
    if (name == u"djTrack") {
        const auto *i = lib->item(id);
        if (!i) return {};
        const auto ids = bin.targets(id);
        MenuRows l{MenuRow(QStringLiteral("Play"), [this, id] { engine->dj.start(shown, id); }).with(QStringLiteral("play")), MenuRow(QStringLiteral("Edit…"), [this, id] { engine->inspect(id); }).with(QStringLiteral("slider.horizontal.3")), MenuRow::line(),
            MenuRow(engine->catalog.isMissing(*i) ? QStringLiteral("Locate file…") : QStringLiteral("Replace file…"), [this, id] { engine->locate(id); })};
        if (const auto path = engine->catalog.path(*i)) l << MenuRow(revealTitle(), [p = *path] { desktop::reveal({p}); }).with(QStringLiteral("folder"));
        MenuRows to;
        for (const auto &p : lib->djPlaylists()) if (p.id != shown) to << MenuRow(p.name, [lib, ids, t = p.id] { lib->move(ids, t); });
        if (!to.isEmpty()) l << MenuRow::menu(QStringLiteral("Move to"), to);
        return l << MenuRow::line() << MenuRow(QStringLiteral("Remove from playlist"), [this, ids] { engine->remove(ids); }).asDanger().with(QStringLiteral("trash"));
    }
    return {};
}

} // namespace amvon::mediaui
