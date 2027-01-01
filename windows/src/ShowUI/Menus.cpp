#include "Menus.h"
#include "Core/Words.h"
#include "Core/Desktop.h"
#include "Desk.h"
#include "Render/Fields.h"
#include "Render/SlideRenderer.h"
#include <QFileInfo>
#include <QGuiApplication>
#include <QQmlEngine>

namespace amvon {

static Menus *theMenus = nullptr;
Menus::Menus(ShowModel *m, QObject *parent) : QObject(parent), show(m), lib(m->library) { theMenus = this; }
Menus::~Menus() { if (theMenus == this) theMenus = nullptr; }
Menus *Menus::create(QQmlEngine *, QJSEngine *) { if (theMenus) QQmlEngine::setObjectOwnership(theMenus, QQmlEngine::CppOwnership); return theMenus; }

QVariantList Menus::rows(const QString &name, const QVariant &what) { return open.open(build(name, what)); }
void Menus::run(int id)
{
    const auto *r = open.row(id);
    if (!r || !r->run) return;
    // The menu closes first and gives the keyboard back. A dialog opened from inside it would lose that again.
    QMetaObject::invokeMethod(this, [f = r->run] { f(); }, Qt::QueuedConnection);
}

MenuRows Menus::build(const QString &name, const QVariant &what)
{
    auto *s = show;
    if (name == u"slide") return slide(what.toString());
    if (name == u"board") return board();
    if (name == u"advance") return {{QStringLiteral("Set auto-advance…"), [s] { s->questions->present(Sheet::advance(s->selection->targets())); }}, MenuRow(QStringLiteral("Turn off for all slides"), [s] { s->changes->setAdvance(std::nullopt, std::nullopt, false); }).when(s->changes->advanceSummary() != u"Manual")};
    if (name == u"view") return {
        MenuRow(QStringLiteral("Draw slides in the theme of the current look"), [s] { s->options->setUsesTheme(!s->options->usesTheme()); }).on(s->options->usesTheme()),
        MenuRow(QStringLiteral("Show background pictures"), [s] { s->options->setShowsMedia(!s->options->showsMedia()); }).on(s->options->showsMedia()),
        MenuRow::line(),
        MenuRow(QStringLiteral("Click shows the slide"), [s] { s->options->setClickShows(!s->options->clickShows()); }).on(s->options->clickShows()),
        MenuRow(QStringLiteral("Go on with the next playlist entry"), [s] { s->options->setContinuesPlaylist(!s->options->continuesPlaylist()); }).on(s->options->continuesPlaylist())};
    if (name == u"layer") return s->document() ? layer({s->document()->path()}) : MenuRows();
    if (name == u"arrangement") {
        if (!s->document()) return {};
        const auto now = s->arrangements->id();
        MenuRows l{MenuRow(QStringLiteral("Group order"), [s] { s->arrangements->use(std::nullopt); }).on(!now)};
        for (const auto &a : s->document()->content().arrangements) l.append(MenuRow(a.name(), [s, id = a.id()] { s->arrangements->use(id); }).on(a.id() == now));
        return l << MenuRow::line() << MenuRow(QStringLiteral("New arrangement…"), [s] { s->arrangements->ask(); }) << MenuRow(s->arrangements->isOpen() ? QStringLiteral("Close editor") : QStringLiteral("Edit arrangement"), [s] { s->arrangements->setOpen(!s->arrangements->isOpen()); });
    }
    if (name == u"arrangementActions") {
        const auto id = s->arrangements->id();
        if (!id) return {};
        const QString title = s->arrangements->name();
        return {{QStringLiteral("Rename…"), [s, id, title] { s->questions->present(Sheet::ask(QStringLiteral("Rename arrangement"), title, QStringLiteral("Rename"), [s, id](const QString &n) { s->slides->edit(QStringLiteral("Rename arrangement"), [&](ProPresentation &p) { order::renameArrangement(p, *id, n); }); })); }},
                {QStringLiteral("Duplicate"), [s, title] { s->arrangements->duplicate(title + QStringLiteral(" copy")); }},
                {QStringLiteral("Start again from group order"), [s] { QStringList all; for (const auto &g : s->document()->content().groups) all.append(g.id()); s->arrangements->edit(QStringLiteral("Reset arrangement"), [&](QStringList &l) { l = all; }); }},
                MenuRow::line(), MenuRow(QStringLiteral("Delete arrangement"), [s] { s->arrangements->remove(); }).asDanger()};
    }
    if (name == u"chip") {
        const int i = what.toInt(), n = int(s->arrangements->orderChips().size());
        return {{QStringLiteral("Repeat"), [s, i] { s->arrangements->repeatChip(i); }}, MenuRow(QStringLiteral("Move earlier"), [s, i] { s->arrangements->moveChip(i, i - 1); }).when(i > 0), MenuRow(QStringLiteral("Move later"), [s, i] { s->arrangements->moveChip(i, i + 2); }).when(i < n - 1), {QStringLiteral("Remove"), [s, i] { s->arrangements->removeChip(i); }}};
    }
    if (name == u"screens") {
        MenuRows l;
        const auto now = s->options->previewScreen();
        for (const auto &x : s->context->workspace()->screens.items()) if (!x.isStage) l.append(MenuRow(x.name, [s, id = x.id] { s->options->change([&](ShowOptions &o) { o.previewScreen = id; }); }).on(x.id == now));
        return l;
    }
    if (name == u"addLibrary") return {{QStringLiteral("New library…"), [this] { lib->libraries->newLibrary(); }}, {QStringLiteral("Add folder…"), [this] { lib->libraries->addFolder(); }}};
    if (name == u"addPlaylist") return {{QStringLiteral("New playlist…"), [this] { lib->plans->ask(); }}};
    if (name == u"addToPlaylist") return lib->currentPlaylist() ? addToPlaylist(lib->currentPlaylist()->id, {}) : MenuRows();
    if (name == u"source") { const int r = what.toInt(); return r >= 0 && r < lib->sources->list().size() ? source(lib->sources->list()[r]) : MenuRows(); }
    if (name == u"row") return lib->currentPlaylist() ? entry(what.toInt()) : presentations(lib->pathsOf(what.toInt()));
    if (name == u"hit") { const int r = what.toInt(); return r >= 0 && r < lib->search->hits().size() ? presentations({lib->search->hits()[r].path}) : MenuRows(); }
    return {};
}

// MARK: Slides
MenuRows Menus::board()
{
    auto *s = show;
    return {{QStringLiteral("Add slide"), [s] { s->order->addSlide(); }}, MenuRow(QStringLiteral("Paste"), [s] { s->order->paste(); }).when(s->order->canPaste()), {QStringLiteral("Select all"), [s] { s->selection->selectAll(); }}};
}
MenuRows Menus::groupChoice(const std::function<void(const NamedColor &)> &f)
{
    MenuRows l;
    for (const auto &g : show->context->workspace()->groupColors.items()) l.append(MenuRow(g.name, [f, g] { f(g); }).with(g.color.color()));
    l.append({QStringLiteral("Other…"), [s = show, f] { s->questions->present(Sheet::ask(QStringLiteral("New group"), {}, QStringLiteral("Create"), [f](const QString &n) { NamedColor c; c.name = n; c.color = ProColor{0.42, 0.45, 0.50}; f(c); })); }});
    return l;
}
MenuRows Menus::groupMenu(const SlideEntry::Group &g)
{
    auto *s = show;
    MenuRows colors;
    for (const auto &c : s->context->workspace()->groupColors.items())
        colors.append(MenuRow(c.name, [s, g, c] { s->slides->edit(QStringLiteral("Change group colour"), [&](ProPresentation &p) { order::changeGroup(p, g.id, [&](ProGroup &x) { x.setColor(c.color); }); }); }).with(c.color.color()));
    MenuRows l{
        {QStringLiteral("Rename group…"), [s, g] { s->questions->present(Sheet::ask(QStringLiteral("Rename group"), g.name, QStringLiteral("Rename"), [s, g](const QString &n) {
            NamedColor c;
            c.name = n;
            c.color = g.color.value_or(ProColor{1, 1, 1});
            if (!g.key.isEmpty()) c.key = g.key;
            s->slides->edit(QStringLiteral("Rename group"), [&](ProPresentation &p) { order::changeGroup(p, g.id, [&](ProGroup &x) { order::restyle(x, c); }); });
        })); }},
        MenuRow::menu(QStringLiteral("Group colour"), colors),
        {QStringLiteral("Group key…"), [s, g] { s->questions->present(Sheet::hotKey(QStringLiteral("Key for “%1”").arg(g.name), g.key.isEmpty() ? std::nullopt : ProKey::code(g.key), [s, g](std::optional<int> k) { s->slides->edit(QStringLiteral("Change group key"), [&](ProPresentation &p) { order::changeGroup(p, g.id, [&](ProGroup &x) { x.setHotKey(k); }); }); })); }},
        {QStringLiteral("Select group"), [s, g] { for (const auto &e : s->slides->list()) if (e.group.occurrence == g.occurrence) { const auto one = e; s->selection->selectGroup(one); return; } }},
        {QStringLiteral("Duplicate group"), [s, g] { QStringList made; s->slides->edit(QStringLiteral("Duplicate group"), [&](ProPresentation &p) { made = order::duplicateGroup(p, g.id); }); s->selection->selectCues(made); }}};
    if (s->arrangements->isArranged()) l.append({QStringLiteral("Remove from arrangement"), [s, g] { s->arrangements->removeGroup(g.occurrence); }});
    l.append(MenuRow(QStringLiteral("Delete group"), [s, g] { s->slides->edit(QStringLiteral("Delete group"), [&](ProPresentation &p) { order::deleteGroup(p, g.id); }); }).asDanger());
    return l;
}
MenuRows Menus::transition(const std::optional<Transition> &current, const std::function<void(const std::optional<Transition> &)> &f)
{
    MenuRows l{{QStringLiteral("Same as presentation"), [f] { f(std::nullopt); }}, MenuRow::line()}, times;
    for (int n = 0; n <= int(Transition::Kind::Wipe); ++n) {
        const auto k = Transition::Kind(n);
        const double was = current && current->duration > 0 ? current->duration : 0.5;
        l.append(MenuRow(title(k), [f, k, was] { f(Transition{k, k == Transition::Kind::Cut ? 0 : was}); }).on(current && current->kind == k));
    }
    for (const double s : {0.2, 0.3, 0.5, 0.75, 1.0, 1.5, 2.0, 3.0})
        times.append(MenuRow(numbers::text(s) + QStringLiteral(" s"), [f, s, current] { f(Transition{current && current->kind != Transition::Kind::Cut ? current->kind : Transition::Kind::Dissolve, s}); }).on(current && current->duration == s));
    return l << MenuRow::line() << MenuRow::menu(QStringLiteral("Duration"), times);
}
MenuRows Menus::media(const MediaItem &m, bool inList, const std::function<void(const std::function<void(MediaItem &)> &)> &change)
{
    MenuRows l;
    for (const auto &v : MediaChoices::rows(m, inList)) {
        const auto r = v.toMap();
        const QString title = r.value(QStringLiteral("title")).toString(), choice = r.value(QStringLiteral("choice")).toString();
        if (r.value(QStringLiteral("isHeader")).toBool()) { l.append(MenuRow::heading(title)); continue; }
        // One that only tells how it is, such as the number of loops, cannot be chosen.
        l.append(MenuRow(title, choice.isEmpty() ? std::function<void()>() : [change, choice, inList] { change([choice, inList](MediaItem &i) { MediaChoices::apply(choice, i, inList); }); }).on(r.value(QStringLiteral("checked")).toBool()));
    }
    return l;
}
/// Every kind of action a slide can carry, filled from the workspace's own lists.
MenuRows Menus::action(const Cues &ids)
{
    auto *s = show;
    auto *ws = s->context->workspace();
    using C = amvon::Command;
    auto run = [s, ids](const QString &t, const C &c) { return MenuRow(t, [s, ids, c] { s->changes->add(c, ids); }); };
    auto orNote = [](const MenuRows &l, const QString &none) { return l.isEmpty() ? MenuRows{MenuRow::note(none)} : l; };
    MenuRows macros, looks, clear{run(QStringLiteral("Everything"), C::clearAll())}, timers, props, stage;
    for (const auto &m : ws->macros.items()) macros.append(run(m.name, C::macro(m.id, m.name)));
    for (const auto &l : ws->looks.items()) looks.append(run(l.name, C::look(l.id)));
    for (const auto &t : ClearTarget::all()) clear.append(run(t.title, C::clear(t.layer)));
    for (const auto &t : ws->timers.items())
        timers.append(MenuRow::menu(t.name, {run(QStringLiteral("Start"), C::timer(t.id, C::TimerCommand::Start)), run(QStringLiteral("Stop"), C::timer(t.id, C::TimerCommand::Stop)), run(QStringLiteral("Reset"), C::timer(t.id, C::TimerCommand::Reset))}));
    for (const auto &p : ws->props.items()) props.append(MenuRow::menu(p.name, {run(QStringLiteral("Show"), C::prop(p.id, true)), run(QStringLiteral("Hide"), C::prop(p.id, false))}));
    if (!ws->stageLayouts.items().isEmpty())
        for (const auto &x : ws->screens.items()) if (x.isStage) { MenuRows l; for (const auto &y : ws->stageLayouts.items()) l.append(run(y.name, C::stageLayout(x.id, y.id))); stage.append(MenuRow::menu(x.name, l)); }
    return {MenuRow(QStringLiteral("Picture, video or sound…"), [s, ids] { s->media->choose(ids); }).with(QStringLiteral("photo.on.rectangle")),
            MenuRow::menu(QStringLiteral("Macro"), orNote(macros, QStringLiteral("None yet")), QStringLiteral("square.stack.3d.up")),
            MenuRow::menu(QStringLiteral("Look"), orNote(looks, QStringLiteral("None yet")), QStringLiteral("rectangle.3.group")),
            MenuRow::menu(QStringLiteral("Clear"), clear, QStringLiteral("xmark.circle")),
            MenuRow::menu(QStringLiteral("Timer"), orNote(timers, QStringLiteral("No timers yet")), QStringLiteral("timer")),
            MenuRow::menu(QStringLiteral("Prop"), orNote(props, QStringLiteral("No props yet")), QStringLiteral("seal")),
            MenuRow::menu(QStringLiteral("Stage layout"), orNote(stage, ws->stageLayouts.items().isEmpty() ? QStringLiteral("No stage layouts yet") : QStringLiteral("No stage screens yet")), QStringLiteral("person.wave.2"))};
}
/// Everything that can be done with the clicked slide, or with the selection when it holds the clicked slide.
MenuRows Menus::slide(const QString &id)
{
    auto *s = show;
    const auto *found = s->slides->entry(id);
    if (!found) return {};
    const SlideEntry e = *found;
    const Cues ids = s->selection->targets(id);
    const bool many = ids.size() > 1;
    bool anyOn = false, anyAction = false;
    for (const auto &x : s->slides->list()) if (ids.contains(x.cueID())) { anyOn |= x.info->isEnabled; anyAction |= !x.info->badges.isEmpty(); }
    bool hasEditor = false;
    for (const auto &m : s->context->ui()->entries(QStringLiteral("mode"))) hasEditor |= m.toMap().value(QStringLiteral("id")) == QStringLiteral("edit");

    MenuRows l{
        MenuRow(QStringLiteral("Show now"), [s, e] { s->show(e); }).when(e.info->isEnabled),
        MenuRow(s->slides->announces() ? QStringLiteral("Show as main slide") : QStringLiteral("Show as announcement"), [s, e, to = !s->slides->announces()] { s->show(e, to); }).when(e.info->isEnabled),
        MenuRow::line(),
        MenuRow(QStringLiteral("Quick edit"), [s, id] { s->quickEdit(id); }).when(s->canQuickEdit(e)),
        MenuRow(QStringLiteral("Edit slide"), [s, id] { s->selection->set({id}); s->context->ui()->setMode(QStringLiteral("edit")); }).when(hasEditor),
        {QStringLiteral("Add slide after"), [s, id] { s->order->addSlide(id); }},
        {QStringLiteral("Cut"), [s, ids] { s->order->cut(ids); }},
        {QStringLiteral("Copy"), [s, ids] { s->order->copy(ids); }},
        MenuRow(QStringLiteral("Paste after"), [s, id] { s->order->paste(id); }).when(s->order->canPaste()),
        {many ? QStringLiteral("Duplicate slides") : QStringLiteral("Duplicate slide"), [s, ids] { s->order->duplicate(ids); }},
        MenuRow(many ? QStringLiteral("Delete slides") : QStringLiteral("Delete slide"), [s, ids] { s->order->remove(ids); }).asDanger(),
        {anyOn ? QStringLiteral("Disable") : QStringLiteral("Enable"), [s, ids] { s->changes->toggleEnabled(ids); }},
        MenuRow::line()};

    MenuRows group;
    if (many) group << MenuRow::heading(QStringLiteral("These %1 slides").arg(ids.size())) << groupChoice([s, ids](const NamedColor &c) { s->changes->assign(ids, c); });
    else group << MenuRow::heading(s->arrangements->isArranged() ? QStringLiteral("From this slide to the end of its group") : QStringLiteral("This slide and all after it")) << groupChoice([s, id](const NamedColor &c) { s->changes->assignFrom(id, c); })
               << MenuRow::menu(QStringLiteral("Only this slide"), groupChoice([s, ids](const NamedColor &c) { s->changes->assign(ids, c); }));
    group << MenuRow::line() << groupMenu(e.group);
    l.append(MenuRow::menu(QStringLiteral("Group"), group));

    MenuRows labels{{QStringLiteral("None"), [s, ids] { s->changes->setLabel(std::nullopt, ids); }}};
    for (const auto &x : s->context->workspace()->slideLabels.items()) labels.append(MenuRow(x.name, [s, ids, x] { s->changes->setLabel(ProLabel{x.name, x.color}, ids); }).with(x.color.color()));
    labels << MenuRow::line() << MenuRow(QStringLiteral("Other…"), [s, ids, was = e.info->label] {
        s->questions->present(Sheet::ask(QStringLiteral("Slide label"), was ? was->text : QString(), QStringLiteral("Set"), [s, ids, was](const QString &n) { s->changes->setLabel(ProLabel{n, was ? was->color : std::nullopt}, ids); }));
    });
    l.append(MenuRow::menu(QStringLiteral("Label"), labels));
    l.append({QStringLiteral("Hot key…"), [s, ids, many, was = e.info->cue.hotKey()] { s->questions->present(Sheet::hotKey(many ? QStringLiteral("Key for these slides") : QStringLiteral("Key for this slide"), was, [s, ids](std::optional<int> k) { s->changes->setHotKey(k, ids); })); }});
    l.append(MenuRow::menu(QStringLiteral("Transition"), transition(e.info->transition, [s, ids](const std::optional<Transition> &t) { s->changes->setTransition(t, ids); })));
    l.append({QStringLiteral("Auto-advance…"), [s, ids] { s->questions->present(Sheet::advance(ids)); }});
    l.append(MenuRow::line());

    for (const auto &m : s->media->of(ids)) {
        const QString name = m.kind == MediaItem::Kind::Image ? (many ? QStringLiteral("Pictures on these slides") : QStringLiteral("Picture")) : m.kind == MediaItem::Kind::Audio ? (many ? QStringLiteral("Sounds on these slides") : QStringLiteral("Sound"))
                                                                                                                                                        : many ? QStringLiteral("Videos on these slides") : QStringLiteral("Video");
        l.append(MenuRow::menu(name, media(m, false, [s, ids, kind = m.kind](const std::function<void(MediaItem &)> &f) { s->media->change(kind, ids, f); })));
    }
    l.append(MenuRow::menu(QStringLiteral("Add action"), action(ids)));
    if (anyAction) {
        MenuRows a;
        for (const auto &b : e.info->badges)
            a.append(MenuRow::menu(b.title + (b.isEnabled ? QString() : QStringLiteral(" (off)")), {{b.isEnabled ? QStringLiteral("Switch off") : QStringLiteral("Switch on"), [s, b, cue = e.cueID()] { s->changes->toggleAction(b.id, cue); }}, {QStringLiteral("Remove"), [s, b, cue = e.cueID()] { s->changes->removeAction(b.id, cue); }}}, b.symbol));
        a << MenuRow::line() << MenuRow(many ? QStringLiteral("Remove all from %1 slides").arg(ids.size()) : QStringLiteral("Remove all"), [s, ids] { s->changes->removeActions(ids); });
        l.append(MenuRow::menu(QStringLiteral("Actions on this slide"), a));
    }
    return l;
}

// MARK: Sidebar
/// The two layers slides can go to, for one presentation or several.
MenuRows Menus::layer(const QStringList &paths)
{
    const bool some = std::any_of(paths.begin(), paths.end(), [&](const QString &p) { return lib->isAnnouncement(p); }), all = !paths.isEmpty() && std::all_of(paths.begin(), paths.end(), [&](const QString &p) { return lib->isAnnouncement(p); });
    return {MenuRow::heading(QStringLiteral("Show on layer")), MenuRow(QStringLiteral("Main slides"), [this, paths] { lib->setAnnouncement(false, paths); }).on(!some).with(QStringLiteral("rectangle.on.rectangle")),
            MenuRow(QStringLiteral("Announcements"), [this, paths] { lib->setAnnouncement(true, paths); }).on(all).with(QStringLiteral("megaphone"))};
}
MenuRows Menus::addToPlaylist(const QUuid &list, const QUuid &before)
{
    return {{QStringLiteral("Presentations…"), [this, list, before] { show->questions->present(Sheet::pick(list, before)); }}, {QStringLiteral("Media…"), [this, list, before] { lib->plans->addMedia(list, before); }}, {QStringLiteral("Heading…"), [this, list, before] { lib->plans->addHeader(list, before); }},
            {QStringLiteral("Placeholder…"), [this, list, before] { lib->plans->addPlaceholder(list, before); }}};
}
static bool canPasteSlides() { return SlideClip::isIn(desk::copied()); }
MenuRows Menus::presentations(const QStringList &paths)
{
    if (paths.isEmpty()) return {};
    MenuRows l, homes, plans;
    const QString one = paths.first();
    if (paths.size() == 1) l << MenuRow(QStringLiteral("Open"), [this, one] { lib->open(one); }) << MenuRow(QStringLiteral("Rename…"), [this, one] { lib->libraries->rename(one); });
    l << layer(paths) << MenuRow::line();
    if (paths.size() == 1) l.append(MenuRow(QStringLiteral("Paste slides at the end"), [this, one] { if (lib->open(one)) show->order->pasteAtEnd(); }).when(canPasteSlides()));
    l.append({QStringLiteral("Duplicate"), [this, paths] { lib->libraries->duplicate(paths); }});
    for (const auto &x : lib->libraries->all())
        if (!std::all_of(paths.begin(), paths.end(), [&](const QString &p) { return files::same(QFileInfo(p).absolutePath(), x.path); })) homes.append({x.name, [this, paths, x] { lib->libraries->move(paths, x); }});
    for (const auto &p : lib->plans->all()) plans.append({p.name, [this, paths, id = p.id] { lib->plans->insert(paths, id); }});
    if (plans.isEmpty()) plans.append(MenuRow::note(QStringLiteral("No playlists yet")));
    return l << MenuRow::menu(QStringLiteral("Move to library"), homes) << MenuRow::menu(QStringLiteral("Add to playlist"), plans) << MenuRow(desktop::revealTitle(), [paths] { desktop::reveal(paths); }) << MenuRow::line()
             << MenuRow(QStringLiteral("Move to Recycle Bin…"), [this, paths] { lib->libraries->trash(paths); }).asDanger();
}
MenuRows Menus::source(const SideRow &r)
{
    if (r.kind == u"library") {
        const QString path = r.key.mid(8);
        for (const auto &x : lib->libraries->all()) {
            if (!files::same(x.path, path)) continue;
            MenuRows l{{QStringLiteral("New presentation…"), [this, x] { lib->setSource(LibraryModel::Source::library(x.path)); lib->libraries->newPresentation(); }}, {desktop::revealTitle(), [x] { desktop::reveal({x.path}); }}};
            if (!x.isExternal) l.append({QStringLiteral("Rename…"), [this, x] { lib->libraries->rename(x); }});
            return l << MenuRow::line() << MenuRow(x.isExternal ? QStringLiteral("Remove from list…") : QStringLiteral("Move to Recycle Bin…"), [this, x] { lib->libraries->remove(x); }).asDanger();
        }
    }
    if (r.kind == u"folder") return {{QStringLiteral("New playlist here…"), [this, f = r.name] { lib->plans->ask(f); }}, {QStringLiteral("Rename folder…"), [this, f = r.name] { lib->plans->renameFolder(f); }}, {QStringLiteral("Remove folder, keep playlists"), [this, f = r.name] { lib->plans->renameFolder(f, std::nullopt); }}};
    const auto *found = r.kind == u"playlist" ? lib->plans->find(QUuid::fromString(r.key.mid(9))) : nullptr;
    if (!found) return {};
    const Playlist p = *found;
    MenuRows to;
    if (p.folder) to.append({QStringLiteral("No folder"), [this, id = p.id] { lib->plans->move(id, std::nullopt); }});
    for (const auto &f : lib->plans->folders()) if (p.folder != f) to.append({f, [this, id = p.id, f] { lib->plans->move(id, std::optional(f)); }});
    to << MenuRow::line() << MenuRow(QStringLiteral("New folder…"), [this, p] { lib->plans->newFolder(p); });
    return {{QStringLiteral("Rename…"), [this, p] { lib->plans->rename(p); }}, {QStringLiteral("Duplicate"), [this, p] { lib->plans->duplicate(p); }}, MenuRow::menu(QStringLiteral("Move to folder"), to), MenuRow::line(), MenuRow(QStringLiteral("Delete…"), [this, p] { lib->plans->remove(p); }).asDanger()};
}
MenuRows Menus::entry(int row)
{
    using K = PlaylistItem::Content::Kind;
    const auto *found = lib->itemAt(row);
    if (!found) return {};
    const PlaylistItem i = *found;
    const QUuid list = lib->currentPlaylist()->id;
    const auto ids = lib->itemsOf(row);
    MenuRows l{{QStringLiteral("Rename…"), [this, i, list] { lib->plans->renameItem(i, list); }}};
    if (i.content.kind == K::Presentation) {
        QStringList paths;
        for (const auto &x : lib->currentPlaylist()->items) if (ids.contains(x.id) && x.content.kind == K::Presentation) if (const QString p = lib->homes->find(x); !p.isEmpty()) paths.append(p);
        const QString file = lib->homes->find(i);
        l << MenuRow(QStringLiteral("Paste slides at the end"), [this, i, list, file] { lib->open(i, list); if (show->document() && files::same(show->document()->path(), file)) show->order->pasteAtEnd(); }).when(canPasteSlides() && !file.isEmpty())
          << MenuRow(desktop::revealTitle(), [file] { desktop::reveal({file}); }).when(!file.isEmpty());
        if (!paths.isEmpty()) l << layer(paths);
        l << MenuRow::line();
    }
    if (i.content.kind == K::Media) if (const auto m = show->media->binItem(i.content.path)) l << media(*m, true, [s = show, p = i.content.path](const std::function<void(MediaItem &)> &f) { s->media->changeBin({p}, f); }) << MenuRow::line();
    if (i.content.kind == K::Header) {
        MenuRows colors;
        for (const auto &g : show->context->workspace()->groupColors.items())
            colors.append(MenuRow(g.name, [this, i, list, g] { lib->plans->setColor(g.color, i.id, list); }).with(g.color.color()).on(g.color == i.content.color));
        l.append(MenuRow::menu(QStringLiteral("Colour"), colors));
    }
    return l << MenuRow::menu(QStringLiteral("Insert before"), addToPlaylist(list, i.id)) << MenuRow::line()
             << MenuRow(ids.size() > 1 ? QStringLiteral("Remove %1 entries").arg(ids.size()) : QStringLiteral("Remove from playlist"), [this, ids, list] { lib->plans->removeItems(ids, list); }).asDanger();
}

} // namespace amvon
