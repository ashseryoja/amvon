#include "Desk.h"
#include <QDir>
#include <QKeyEvent>
#include <QLocale>
#include <QThreadPool>

namespace amvon::mediaui {

namespace { MediaDesk *one = nullptr; }

MediaDesk::MediaDesk(MediaEngine *e) : engine(e), bin(e, Bin::Kind::Media), tracks(e, Bin::Kind::Audio), dj(e), inspector(e)
{
    one = this;
    fields();
    e->browser->firstKeys = [this](const KeyShortcut &k, bool isRepeat) { return dj.keys.trigger(k, isRepeat); };
    connect(&e->settings, &SettingsBox::changed, this, [this] { settings.refresh(); emit outputsChanged(); emit codecsChanged(); });
    connect(&e->context->workspace()->mediaRules, &StoreBase::changed, this, [this] { settings.refresh(); });
    connect(e->context->live(), &LiveState::transitionsChanged, this, [this] { settings.refresh(); });
    connect(e, &MediaEngine::noticeChanged, this, &MediaDesk::noticeChanged);
    connect(e, &MediaEngine::queueChanged, this, &MediaDesk::upNextChanged);
    connect(&e->context->workspace()->media, &StoreBase::changed, this, &MediaDesk::playlistsChanged);
    connect(&e->outputs, &SoundOutputs::changed, this, &MediaDesk::outputsChanged);
    connect(&e->context->workspace()->screens, &StoreBase::changed, this, [this] { emit screensChanged(); settings.refresh(); });
}
MediaDesk::~MediaDesk() { engine->browser->firstKeys = {}; if (one == this) one = nullptr; }
MediaDesk *MediaDesk::instance() { return one; }
MediaDesk *MediaDesk::create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(one, QJSEngine::CppOwnership); return one; }

void MediaDesk::fields()
{
    auto *box = &engine->settings;
    auto *live = engine->context->live();
    auto *w = engine->context->workspace();
    const auto number = [&](const char *name, double MediaSettings::*k, double from, double to) {
        settings.put(QString::fromLatin1(name), [box, k] { return box->value().*k; }, [=](const QVariant &v) { const double x = v.toDouble(); if (std::isfinite(x)) box->edit([&](auto &s) { s.*k = std::clamp(x, from, to); }); });
    };
    number("masterVolume", &MediaSettings::masterVolume, 0, 1); number("jump", &MediaSettings::jump, 1, 600); number("thumbnailWidth", &MediaSettings::thumbnailWidth, 84, 260);
    number("crossfade", &MediaSettings::crossfade, 0, 30); number("fadeIn", &MediaSettings::fadeIn, 0, 30); number("fadeOut", &MediaSettings::fadeOut, 0, 30);
    const auto flag = [&](const char *name, bool MediaSettings::*k) { settings.put(QString::fromLatin1(name), [box, k] { return box->value().*k; }, [=](const QVariant &v) { box->edit([&](auto &s) { s.*k = v.toBool(); }); }); };
    flag("showsList", &MediaSettings::showsList); flag("hidesLists", &MediaSettings::hidesLists); flag("importForeground", &MediaSettings::importForeground);
    put<MediaScaling>(settings, QStringLiteral("importScaling"), [box] { return box->value().importScaling; }, [box](MediaScaling x) { box->edit([&](auto &s) { s.importScaling = x; }); });
    put<PlaybackMode>(settings, QStringLiteral("importPlayback"), [box] { return box->value().importPlayback; }, [box](PlaybackMode x) { box->edit([&](auto &s) { s.importPlayback = x; }); });
    put<PlaybackMode>(settings, QStringLiteral("audioPlayback"), [box] { return box->value().audioPlayback; }, [box](PlaybackMode x) { box->edit([&](auto &s) { s.audioPlayback = x; }); });
    settings.put(QStringLiteral("outputDevice"), [box] { return box->outputDevice().value_or(QString()); }, [box](const QVariant &v) { const QString id = v.toString(); box->setOutputDevice(id.isEmpty() ? std::nullopt : std::optional(id)); });
    settings.put(QStringLiteral("copiesMedia"), [w] { return w->copiesMedia(); }, [w](const QVariant &v) { w->setCopiesMedia(v.toBool()); });
    // How one picture or video gives way to the next. It belongs to the output, not to this module.
    put<Transition::Kind>(settings, QStringLiteral("transitionKind"), [live] { return live->mediaTransition().kind; }, [live](Transition::Kind k) { auto t = live->mediaTransition(); t.kind = k; live->setMediaTransition(t); });
    settings.put(QStringLiteral("transitionLength"), [live] { return live->mediaTransition().duration; }, [live](const QVariant &v) { auto t = live->mediaTransition(); t.duration = std::clamp(v.toDouble(), 0.0, 30.0); live->setMediaTransition(t); });

    const auto rec = [box](auto f) { box->edit([&](MediaSettings &s) { f(s.recording); }); };
    settings.put(QStringLiteral("recordScreen"), [box, w] { const auto &s = box->value().recording.screen; return s && w->screens.find(*s) ? text(*s) : QString(); }, [rec](const QVariant &v) { const QUuid id(v.toString()); rec([&](auto &r) { r.screen = id.isNull() ? std::nullopt : std::optional(id); }); });
    settings.put(QStringLiteral("recordHeight"), [box] { return box->value().recording.height; }, [rec](const QVariant &v) { rec([&](auto &r) { r.height = v.toInt(); }); });
    settings.put(QStringLiteral("recordRate"), [box] { return box->value().recording.frameRate; }, [rec](const QVariant &v) { rec([&](auto &r) { r.frameRate = v.toInt(); }); });
    put<RecordingSettings::Codec>(settings, QStringLiteral("recordCodec"), [box] { return box->value().recording.codec; }, [rec](RecordingSettings::Codec c) { rec([&](auto &r) { r.codec = c; }); });
    put<RecordingSettings::Container>(settings, QStringLiteral("recordContainer"), [box] { return box->value().recording.container; }, [rec](RecordingSettings::Container c) { rec([&](auto &r) { r.container = c; }); });
    settings.put(QStringLiteral("recordMegabits"), [box] { return box->value().recording.megabits; }, [rec](const QVariant &v) { rec([&](auto &r) { r.megabits = v.toDouble() <= 0 ? 0 : std::clamp(v.toDouble(), 0.5, 200.0); }); });
    settings.put(QStringLiteral("recordOwnRate"), [box] { return box->value().recording.megabits > 0; }, [this, rec](const QVariant &v) { const double now = std::max(1.0, std::round(recordRate() / 1e6)); rec([&](auto &r) { r.megabits = v.toBool() ? now : 0; }); });
    settings.put(QStringLiteral("recordSound"), [box] { return box->value().recording.includesAudio; }, [rec](const QVariant &v) { rec([&](auto &r) { r.includesAudio = v.toBool(); }); });
    settings.put(QStringLiteral("recordKilobits"), [box] { return box->value().recording.audioKilobits; }, [rec](const QVariant &v) { rec([&](auto &r) { r.audioKilobits = v.toInt(); }); });
    settings.put(QStringLiteral("recordFolder"), [box] { return QDir::toNativeSeparators(box->value().recording.folderPath()); });
    put<WebSearch>(settings, QStringLiteral("webSearch"), [box] { return box->value().webSearch; }, [box](WebSearch x) { box->edit([&](auto &s) { s.webSearch = x; }); });
}

QVariantMap MediaDesk::notice() const
{
    const auto &n = engine->notice();
    return n ? QVariantMap{{QStringLiteral("text"), n->text}, {QStringLiteral("isError"), n->isError}, {QStringLiteral("button"), n->button}} : QVariantMap();
}
void MediaDesk::useNotice()
{
    if (!engine->notice()) return;
    const auto f = engine->notice()->action;
    engine->dismiss();
    if (f) f();
}
QVariantList MediaDesk::outputs() const
{
    const auto entry = [](const QString &v, const QString &t) { return QVariantMap{{QStringLiteral("value"), v}, {QStringLiteral("title"), t}}; };
    QVariantList r{entry(QString(), QStringLiteral("System output"))};
    for (const auto &d : engine->outputs.all()) r.append(entry(d.id, d.name));
    if (const auto d = engine->settings.outputDevice(); d && !engine->outputs.has(*d)) r.append(entry(*d, QStringLiteral("Disconnected device")));
    return r;
}
QVariantList MediaDesk::screens() const
{
    const auto entry = [](const QString &v, const QString &t) { return QVariantMap{{QStringLiteral("value"), v}, {QStringLiteral("title"), t}}; };
    QVariantList r{entry(QString(), QStringLiteral("First audience screen"))};
    for (const auto &s : engine->context->workspace()->screens.items()) if (!s.isStage) r.append(entry(text(s.id), s.name));
    return r;
}
QVariantList MediaDesk::codecs() const
{
    const auto entry = [](RecordingSettings::Codec c, const QString &t) { return QVariantMap{{QStringLiteral("value"), json::name(c)}, {QStringLiteral("title"), t}}; };
    using C = RecordingSettings::Codec;
    const auto now = engine->settings.value().recording.codec;
    QVariantList r{entry(C::H264, QStringLiteral("H.264"))};
    if (hevc.value_or(false) || now == C::Hevc) r.append(entry(C::Hevc, QStringLiteral("HEVC")));
    if (now == C::ProRes) r.append(entry(C::ProRes, QStringLiteral("ProRes 422")));
    return r;
}
QString MediaDesk::codecNote() const
{
    using C = RecordingSettings::Codec;
    const auto now = engine->settings.value().recording.codec;
    if (now == C::ProRes) return QStringLiteral("ProRes can only be written on a Mac. This computer records H.264 instead.");
    return now == C::Hevc && hevc == false ? QStringLiteral("This computer cannot write HEVC. It records H.264 instead.") : QString();
}
void MediaDesk::findCodecs()
{
    if (hevc) return;
    QThreadPool::globalInstance()->start([self = QPointer(this)] {
        const bool can = MovieWriter::can(RecordingSettings::Codec::Hevc);
        QMetaObject::invokeMethod(qApp, [self, can] { if (self) { self->hevc = can; emit self->codecsChanged(); } });
    });
}
void MediaDesk::chooseRecordFolder()
{
    pick::Choice c;
    c.title = QStringLiteral("Folder for recordings"); c.button = QStringLiteral("Choose"); c.folder = true; c.start = engine->settings.value().recording.folderPath();
    pick::open(c, [self = QPointer(this)](const QStringList &l) { if (self) self->engine->settings.edit([&](MediaSettings &s) { s.recording.folder = l.first(); }); });
}
void MediaDesk::editSelected()
{
    for (const auto *b : {&bin, &tracks}) if (!b->anchor().isNull()) { engine->inspect(b->anchor()); return; }
    engine->context->ui()->openWindow(QStringLiteral("media-inspector"));
}
double MediaDesk::recordRate() const
{
    const auto &s = engine->settings.value().recording;
    const ScreenSpec *screen = nullptr;
    for (const auto &x : engine->context->workspace()->screens.items()) if (!x.isStage && (!screen || x.id == s.screen)) screen = &x;
    return screen ? s.bitsPerSecond(s.size(screen->size)) : 0;
}
QVariantMap MediaDesk::recordSpace() const
{
    const auto &s = engine->settings.value().recording;
    const double rate = recordRate() + (s.includesAudio ? s.audioKilobits * 1000.0 : 0);
    const qint64 free = Recorder::freeAt(s.folderPath());
    if (rate <= 0 || free < 0) return {};
    const double hours = double(free) * 8 / rate / 3600;
    return {{QStringLiteral("text"), QLocale().formattedDataSize(free, 1, QLocale::DataSizeSIFormat) + QStringLiteral(", about ") + (hours >= 2 ? QStringLiteral("%1 hours").arg(int(hours)) : QStringLiteral("%1 minutes").arg(std::max(0, int(hours * 60))))}, {QStringLiteral("isLow"), free < Recorder::warnBytes}};
}
QVariantList MediaDesk::scalings() { return choices<MediaScaling>([](MediaScaling s) { return amvon::title(s); }); }
QVariantList MediaDesk::modes() { return choices<PlaybackMode>([](PlaybackMode m) { return mediaui::title(m); }); }
QVariantList MediaDesk::transitions() { return choices<Transition::Kind>([](Transition::Kind k) { return amvon::title(k); }); }

QString MediaDesk::letter(int key, int modifiers, int scan)
{
    const KeyShortcut k(QKeyEvent(QEvent::KeyPress, key, Qt::KeyboardModifiers(modifiers), quint32(scan), 0, 0));
    return k.modifiers == KeyShortcut::Command ? k.character().toUpper() : QString();
}

// MARK: Menus

QVariantList MediaDesk::publish(const MenuLines &l)
{
    QVariantList r;
    for (const auto &m : l) {
        const int id = int(offered.size());
        offered.append(m);
        offered.last().items.clear();
        r.append(QVariantMap{{QStringLiteral("kind"), m.kind == MenuLine::Line ? QStringLiteral("line") : m.kind == MenuLine::Head ? QStringLiteral("head") : m.items.isEmpty() ? QStringLiteral("item") : QStringLiteral("menu")}, {QStringLiteral("title"), m.title}, {QStringLiteral("symbol"), m.symbol},
            {QStringLiteral("enabled"), m.enabled}, {QStringLiteral("danger"), m.danger}, {QStringLiteral("checkable"), m.checkable}, {QStringLiteral("checked"), m.checked}, {QStringLiteral("id"), id}, {QStringLiteral("items"), publish(m.items)}});
    }
    return r;
}
QVariantList MediaDesk::rows(const QString &name, const QString &what) { offered.clear(); return publish(build(name, what)); }
QVariantMap MediaDesk::run(int id)
{
    if (id < 0 || id >= offered.size()) return {};
    const auto m = offered[id];
    if (m.asks) return {{QStringLiteral("title"), m.asks->title}, {QStringLiteral("detail"), m.asks->detail}, {QStringLiteral("action"), m.asks->action}, {QStringLiteral("value"), m.asks->value}, {QStringLiteral("wantsName"), m.asks->wantsName}, {QStringLiteral("id"), id}};
    if (m.run) m.run();
    return {};
}
void MediaDesk::answer(int id, const QString &name)
{
    if (id < 0 || id >= offered.size() || !offered[id].asks) return;
    const auto a = *offered[id].asks;
    if (a.wantsName && name.trimmed().isEmpty()) return;
    a.then(name.trimmed());
}
MenuLines MediaDesk::build(const QString &name, const QString &what)
{
    const QUuid id(what);
    if (name == u"place") return placeMenu(engine->library.playlist(id) && engine->library.playlist(id)->isAudio ? tracks : bin, id);
    if (name == u"places") return placesMenu(bin);
    if (name == u"trackLists") return placesMenu(tracks);
    if (name == u"newPlace") return {newPlace(bin)};
    if (name == u"item") return itemMenu(bin, id);
    if (name == u"track") return itemMenu(tracks, id);
    if (name == u"inputs") {
        QSet<QString> known;
        for (const auto &i : engine->library.inputs()) known.insert(i.path);
        MenuLines l;
        const auto cameras = engine->devices.video();
        for (const auto &d : cameras) if (!known.contains(d.id)) l << MenuLine(d.name, [this, d] { engine->library.addInput(d.name, d.id); });
        if (l.isEmpty()) l << MenuLine::note(cameras.isEmpty() ? QStringLiteral("No cameras found") : QStringLiteral("All cameras are in the list"));
        if (!known.contains(InputSession::patternID)) l << MenuLine::line() << MenuLine(QStringLiteral("Test pattern"), [this] { engine->library.addInput(QStringLiteral("Test pattern"), InputSession::patternID); });
        return l;
    }
    if (name.startsWith(QStringLiteral("dj"))) return dj.menu(name, id);
    if (name == u"start") return startMenu();
    if (name == u"presets") return inspector.presetMenu();
    if (name == u"command") return commandChoices(engine->context, [this, id](const std::optional<Command> &c) { inspector.setMarkerCommand(id, c); });
    return {};
}
MenuLines MediaDesk::startMenu() const
{
    MenuLines l;
    for (const auto &p : engine->library.djPlaylists())
        l << MenuLine(p.name, [this, id = p.id] { engine->context->commands()->run(Command::playlist(id, Command::PlaylistCommand::Press)); }).on(engine->dj.current() == p.id);
    MenuLines rest;
    for (const auto &p : engine->library.playlists(true)) if (!p.items.isEmpty())
        rest << MenuLine(p.name, [this, id = p.id] { if (const auto *from = engine->library.playlist(id)) if (const auto track = engine->library.pick(*from, {}, {}, true)) engine->play(*track); });
    if (!l.isEmpty() && !rest.isEmpty()) l << MenuLine::line();
    return l << rest;
}
MenuLines MediaDesk::placeMenu(Bin &b, const QUuid &id)
{
    const auto *p = engine->library.playlist(id);
    if (!p || id == MediaPlaylist::inputsID()) return {};
    auto *lib = &engine->library;
    MenuLines folders{MenuLine(QStringLiteral("None"), [lib, id] { lib->changePlaylist(id, [](auto &x) { x.folder.reset(); }); }).on(!p->folder)};
    const auto used = foldersOf(b.lists());
    for (const auto &f : used) folders << MenuLine(f, [lib, id, f] { lib->changePlaylist(id, [&](auto &x) { x.folder = f; }); }).on(p->folder == f);
    folders << MenuLine::line() << MenuLine::name(QStringLiteral("New folder…"), QStringLiteral("Folder name"), [&] { QString n = QStringLiteral("Folder"); for (int i = 2; used.contains(n); ++i) n = QStringLiteral("Folder %1").arg(i); return n; }(), [lib, id](const QString &n) { lib->changePlaylist(id, [&](auto &x) { x.folder = n; }); });
    MenuLines l;
    l << MenuLine::name(QStringLiteral("Rename…"), QStringLiteral("Playlist name"), p->name, [lib, id](const QString &n) { lib->changePlaylist(id, [&](auto &x) { x.name = n; }); }).with(QStringLiteral("pencil"))
      << MenuLine::menu(QStringLiteral("Folder"), folders).with(QStringLiteral("folder"));
    if (b.kind == Bin::Kind::Media) l << MenuLine(QStringLiteral("Repeat from the start"), [lib, id, on = p->repeats != true] { lib->changePlaylist(id, [on](auto &x) { x.repeats = on ? std::optional(true) : std::nullopt; }); }).on(p->repeats == true);
    return l << MenuLine::line() << MenuLine::question(QStringLiteral("Delete…"), QStringLiteral("Delete the playlist “%1”?").arg(p->name), QStringLiteral("The files stay on disk."), QStringLiteral("Delete playlist"), [lib, id] { lib->removePlaylist(id); }).with(QStringLiteral("trash"));
}
MenuLine MediaDesk::newPlace(Bin &b) { return MenuLine::name(QStringLiteral("New playlist…"), QStringLiteral("Playlist name"), QStringLiteral("Playlist"), [&b](const QString &n) { b.addPlaylist(n); }, QStringLiteral("Add")).with(QStringLiteral("plus")); }
/// The playlists to choose from, for where there is no column with them.
MenuLines MediaDesk::placesMenu(Bin &b)
{
    MenuLines l;
    const auto all = b.lists();
    const auto now = b.currentID();
    const auto place = [&](const QUuid &id, const QString &t) { return MenuLine(t, [&b, id] { b.choose(id); }).on(b.showsInputs() ? id == MediaPlaylist::inputsID() : id == now); };
    if (b.kind == Bin::Kind::Media) l << place({}, QStringLiteral("All media")) << place(MediaPlaylist::inputsID(), QStringLiteral("Video inputs")) << MenuLine::line();
    for (const auto &p : all) if (!p.folder) l << place(p.id, p.name);
    for (const auto &f : foldersOf(all)) { MenuLines in; for (const auto &p : all) if (p.folder == f) in << place(p.id, p.name); l << MenuLine::menu(f, in).with(QStringLiteral("folder")); }
    if (!l.isEmpty() && l.last().kind != MenuLine::Line) l << MenuLine::line();
    l << newPlace(b);
    // The rest is in the menu of the row where the column is there.
    if (const auto *p = b.current()) for (const auto &x : placeMenu(b, p->id)) if (x.kind != MenuLine::Line) l << x;
    return l;
}
MenuLines MediaDesk::itemMenu(Bin &b, const QUuid &id)
{
    const auto *p = engine->library.item(id);
    if (!p) return {};
    const MediaItem i = *p;
    const auto ids = b.targets(id);
    const bool sound = i.kind == MediaItem::Kind::Audio, isInput = i.kind == MediaItem::Kind::Input;
    auto *lib = &engine->library;
    MenuLines l{MenuLine(QStringLiteral("Play"), [this, i] { engine->play(i); }).with(QStringLiteral("play"))};
    if (sound) l << MenuLine(QStringLiteral("Play after this track"), [this, id] { engine->playAfter(id); });
    else if (!isInput) for (const bool front : {false, true}) l << MenuLine(front ? QStringLiteral("Play instead of the words") : QStringLiteral("Play behind the words"), [this, i, front] { auto x = i; x.isForeground = front; engine->play(x); });
    l << MenuLine(QStringLiteral("Edit…"), [this, id] { engine->inspect(id); }).with(QStringLiteral("slider.horizontal.3")) << MenuLine::line();
    l += mediaChoices(i, true, [lib, ids](const std::function<void(MediaItem &)> &f) { lib->change(ids, f); });
    if (!isInput) {
        l << MenuLine::line();
        if (!sound) l << MenuLine(QStringLiteral("Foreground"), [lib, ids, on = !i.isForeground] { lib->change(ids, [on](MediaItem &x) { x.isForeground = on; }); }).on(i.isForeground) << MenuLine::line();
        l << MenuLine(engine->catalog.isMissing(i) ? QStringLiteral("Locate file…") : QStringLiteral("Replace file…"), [this, id] { engine->locate(id); });
        if (const auto path = engine->catalog.path(i)) l << MenuLine(mediaui::revealTitle(), [path = *path] { pick::reveal(path); }).with(QStringLiteral("folder"));
        l << MenuLine(QStringLiteral("Duplicate"), [lib, ids] { lib->duplicate(ids); }).with(QStringLiteral("plus.square.on.square"));
        if (const auto all = b.lists(); all.size() > 1) { MenuLines to; for (const auto &x : all) to << MenuLine(x.name, [lib, ids, t = x.id] { lib->move(ids, t); }); l << MenuLine::menu(QStringLiteral("Move to"), to); }
    }
    return l << MenuLine::line() << MenuLine(QStringLiteral("Remove from bin"), [&b, ids] { b.remove(ids); }).asDanger().with(QStringLiteral("trash"));
}

} // namespace amvon::mediaui
