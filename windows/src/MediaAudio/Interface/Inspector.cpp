#include "Inspector.h"
#include <QDir>
#include <QFileInfo>

namespace amvon::mediaui {

namespace {
/// A loop that stops after some rounds has a choice of its own, "Times".
bool stops(const MediaItem &i) { return i.kind != MediaItem::Kind::Image && i.playback == PlaybackMode::Loop && i.settings().loopCount; }
}

Inspector::Inspector(MediaEngine *e) : engine(e), markerRows({"time", "name", "command", "hasCommand"})
{
    define();
    clock.setInterval(50);
    connect(&clock, &QTimer::timeout, this, &Inspector::sync);
    connect(e, &MediaEngine::inspectedChanged, this, &Inspector::look);
    connect(&e->context->workspace()->media, &StoreBase::changed, this, &Inspector::look);
    connect(&e->catalog, &MediaCatalog::changed, this, [this](const QString &path) { if (now && now->path == path) { emit itemChanged(); emit playerChanged(); } });
    connect(&e->settings, &SettingsBox::presetsChanged, this, &Inspector::itemChanged);
    // Without an end of its own a file ends where it is over.
    connect(this, &Inspector::playerChanged, &map, [this, was = -1.0]() mutable { if (const double l = length(); l != was) { was = l; map.refresh(); } });
    connect(&e->devices, &CaptureDevices::changed, this, &Inspector::microphonesChanged);
}
void Inspector::define()
{
    static const MediaItem none;
    const auto i = [this]() -> const MediaItem & { return now ? *now : none; };
    const auto text_ = [&](const char *n, std::function<QVariant()> get, std::function<void(MediaItem &, const QVariant &)> set) { map.put(QString::fromLatin1(n), std::move(get), [this, set](const QVariant &v) { change([&](MediaItem &x) { set(x, v); }); }); };
    const auto option = [&](const char *n, std::function<QVariant(const MediaOptions &)> get, std::function<void(MediaOptions &, const QVariant &)> set) { map.put(QString::fromLatin1(n), [i, get] { return get(i().settings()); }, [this, set](const QVariant &v) { change([&](MediaItem &x) { x.editSettings([&](MediaOptions &o) { set(o, v); }); }); }); };
    text_("name", [i] { return i().name; }, [](MediaItem &x, const QVariant &v) { if (const QString n = v.toString().trimmed(); !n.isEmpty()) x.name = n; });
    put<MediaScaling>(map, QStringLiteral("scaling"), [i] { return i().scaling; }, [this](MediaScaling s) { change([s](MediaItem &x) { x.scaling = s; }); });
    put<PlaybackMode>(map, QStringLiteral("playback"), [i] { return i().playback; }, [this](PlaybackMode s) { change([s](MediaItem &x) { x.playback = s; }); });
    text_("end", [i] { return stops(i()) ? -1 : int(mediaEnd(i())); }, [](MediaItem &x, const QVariant &v) { if (const int n = v.toInt(); n >= 0) apply(MediaEnd(n), x); });
    text_("isForeground", [i] { return i().isForeground; }, [](MediaItem &x, const QVariant &v) { x.isForeground = v.toBool(); });
    text_("volume", [i] { return i().volume; }, [](MediaItem &x, const QVariant &v) { x.volume = std::clamp(v.toDouble(), 0.0, 1.0); });
    text_("inPoint", [i] { return i().inPoint; }, [this](MediaItem &x, const QVariant &v) { if (std::isfinite(v.toDouble())) x.inPoint = std::min(std::max(0.0, v.toDouble()), std::max(0.0, x.outPoint.value_or(length()) - 0.1)); });
    text_("outPoint", [this, i] { return i().outPoint.value_or(length()); }, [this](MediaItem &x, const QVariant &v) { const double t = v.toDouble(); if (std::isfinite(t)) x.outPoint = t >= length() - 0.005 ? std::nullopt : std::optional(std::max(t, x.inPoint + 0.1)); });
    option("flipsAcross", [](auto &o) { return o.flipHorizontal; }, [](auto &o, const QVariant &v) { o.flipHorizontal = v.toBool(); });
    option("flipsOver", [](auto &o) { return o.flipVertical; }, [](auto &o, const QVariant &v) { o.flipVertical = v.toBool(); });
    option("softLoop", [](auto &o) { return o.softLoop; }, [](auto &o, const QVariant &v) { o.softLoop = std::clamp(v.toDouble(), 0.0, 5.0); });
    option("loopCount", [](auto &o) { return o.loopCount.value_or(0); }, [](auto &o, const QVariant &v) { o.loopCount = v.toInt() > 0 ? std::optional(v.toInt()) : std::nullopt; });
    option("clearsAtEnd", [](auto &o) { return o.clearsAtEnd; }, [](auto &o, const QVariant &v) { o.clearsAtEnd = v.toBool(); });
    option("stillDuration", [](auto &o) { return o.stillDuration.value_or(10); }, [](auto &o, const QVariant &v) { o.stillDuration = std::max(0.5, v.toDouble()); });
    option("audioDevice", [](auto &o) { return o.audioDevice.value_or(QString()); }, [](auto &o, const QVariant &v) { o.audioDevice = v.toString().isEmpty() ? std::nullopt : std::optional(v.toString()); });
    // General fades are those of the settings, or of the change from one picture to the next.
    for (const bool in : {true, false}) {
        const auto k = in ? &MediaOptions::fadeIn : &MediaOptions::fadeOut;
        const auto general = [this, i, in] { const auto &s = engine->settings.value(); return i().kind == MediaItem::Kind::Audio ? in ? s.fadeIn : s.fadeOut : engine->context->live()->mediaTransition().duration; };
        option(in ? "hasFadeIn" : "hasFadeOut", [k](auto &o) { return (o.*k).has_value(); }, [k, general](auto &o, const QVariant &v) { o.*k = v.toBool() ? std::optional(general()) : std::nullopt; });
        option(in ? "fadeIn" : "fadeOut", [k](auto &o) { return (o.*k).value_or(0); }, [k](auto &o, const QVariant &v) { o.*k = std::clamp(v.toDouble(), 0.0, 30.0); });
    }
    const auto effect = [&](const char *n, double MediaEffects::*k, double from, double to) { option(n, [k](auto &o) { return o.effects.*k; }, [=](auto &o, const QVariant &v) { if (std::isfinite(v.toDouble())) o.effects.*k = std::clamp(v.toDouble(), from, to); }); };
    effect("brightness", &MediaEffects::brightness, -1, 1); effect("contrast", &MediaEffects::contrast, 0, 2); effect("saturation", &MediaEffects::saturation, 0, 2); effect("hue", &MediaEffects::hue, -180, 180); effect("blur", &MediaEffects::blur, 0, 1);
    effect("tintAmount", &MediaEffects::tintAmount, 0, 1); effect("monochrome", &MediaEffects::monochrome, 0, 1); effect("sepia", &MediaEffects::sepia, 0, 1); effect("vignette", &MediaEffects::vignette, 0, 1);
    option("tint", [](auto &o) { const auto &c = o.effects.tint; return QColor::fromRgbF(float(c.r), float(c.g), float(c.b)); }, [](auto &o, const QVariant &v) { const auto c = v.value<QColor>().toRgb(); o.effects.tint = ProColor(c.redF(), c.greenF(), c.blueF()); });
}
QString Inspector::file() const { if (!now || now->kind == MediaItem::Kind::Input) return {}; return QDir::toNativeSeparators(engine->catalog.path(*now).value_or(now->path)); }
double Inspector::length() const
{
    if (player && player->duration()) return *player->duration();
    const auto *i = now ? engine->catalog.info(*now) : nullptr;
    return i ? i->duration.value_or(0) : 0;
}
QVariantList Inspector::ends() const
{
    QVariantList r;
    const auto add = [&](int value, const QString &title) { r.append(QVariantMap{{QStringLiteral("value"), value}, {QStringLiteral("title"), title}}); };
    if (!now) return r;
    for (const auto e : mediaEndChoices(now->kind)) add(int(e), amvon::title(e, *now));
    if (stops(*now)) r.insert(1, QVariantMap{{QStringLiteral("value"), -1}, {QStringLiteral("title"), endOf(*now)}});
    return r;
}
QString Inspector::preset() const
{
    if (now) for (const auto &l : {engine->settings.presets(), EffectPreset::builtIn()}) for (const auto &p : l) if (p.effects == now->settings().effects) return p.name;
    return QStringLiteral("Presets");
}
QVariantList Inspector::microphones() const
{
    QVariantList r{QVariantMap{{QStringLiteral("value"), QString()}, {QStringLiteral("title"), QStringLiteral("None")}}};
    for (const auto &d : engine->devices.audio()) r.append(QVariantMap{{QStringLiteral("value"), d.id}, {QStringLiteral("title"), d.name}});
    return r;
}

/// Another item was chosen, or this one changed.
void Inspector::look()
{
    const auto *i = engine->library.item(engine->inspected());
    const auto before = now;
    now = i ? std::optional(*i) : std::nullopt;
    if (now == before) return;
    if (!now || !before || now->id != before->id || now->path != before->path) { unload(); place = now ? now->inPoint : 0; if (isOpen) load(); emit positionChanged(); emit playerChanged(); }
    else if (player) { auto c = *now; if (c.playback == PlaybackMode::Next) c.playback = PlaybackMode::Stop; player->update(c); }
    map.refresh();
    QList<RowList::Row> rows;
    if (now) for (const auto &m : now->settings().markers) rows.append({text(m.id), {m.time, m.name, mediaui::title(engine->context, m.command ? &*m.command : nullptr), bool(m.command)}});
    markerRows.setRows(rows);
    emit itemChanged();
}

// MARK: The silent player

void Inspector::open(QQuickItem *v) { view = qobject_cast<FeedView *>(v); isOpen = true; look(); unload(); load(); }
void Inspector::close() { isOpen = false; unload(); view = nullptr; }
void Inspector::load()
{
    if (!now || player || !held.isNull()) return;
    if (now->kind == MediaItem::Kind::Input) { if (engine->session(now->id) || now->path == InputSession::patternID) openInput(); return; }
    engine->catalog.want(*now);
    if (!engine->catalog.path(*now)) return;
    auto i = *now;
    if (i.playback == PlaybackMode::Next) i.playback = PlaybackMode::Stop;
    player = engine->preview(i);
    player->onChange = [this] { sync(); emit playerChanged(); };
    if (view && now->kind != MediaItem::Kind::Audio) view->show(player->feed);
    emit playerChanged();
}
void Inspector::openInput()
{
    if (!now || !held.isNull() || !isOpen) return;
    const auto s = engine->hold(now->id);
    if (!s) return;
    held = now->id;
    if (view) view->show(s->feed);
}
void Inspector::unload()
{
    clock.stop();
    if (view) view->show(nullptr);
    if (player) { player->onChange = {}; engine->endPreview(player); player.reset(); }
    if (!held.isNull()) { engine->release(held); held = {}; }
}
void Inspector::sync()
{
    if (!player) { clock.stop(); return; }
    const double p = player->position();
    if (std::abs(p - place) > 0.005) { place = p; emit positionChanged(); }
    // The place is read again only while it moves.
    if (isPlaying() != clock.isActive()) { if (isPlaying()) clock.start(); else clock.stop(); }
}
void Inspector::toggle() { if (!player) return; if (player->isPlaying()) player->pause(); else player->play(); sync(); emit playerChanged(); }
void Inspector::seek(double t) { if (!now) return; if (player) player->seek(t); if (t != place) { place = t; emit positionChanged(); } }
void Inspector::startHere() { change([this](MediaItem &x) { x.inPoint = std::min(place, std::max(0.0, x.outPoint.value_or(length()) - 0.1)); }); }
void Inspector::endHere() { change([this](MediaItem &x) { x.outPoint = place >= length() - 0.05 ? std::nullopt : std::optional(std::max(place, x.inPoint + 0.1)); }); }
void Inspector::reveal() const { if (now) if (const auto p = engine->catalog.path(*now)) desktop::reveal({*p}); }

// MARK: Markers

void Inspector::changeMarkers(const QString &name, const std::function<void(QList<MediaMarker> &)> &f)
{
    if (now) engine->library.change({now->id}, [&](MediaItem &i) { i.editSettings([&](MediaOptions &o) { f(o.markers); std::stable_sort(o.markers.begin(), o.markers.end(), [](const auto &a, const auto &b) { return a.time < b.time; }); }); }, name);
}
void Inspector::addMarker() { changeMarkers(QStringLiteral("Add marker"), [t = place](auto &l) { MediaMarker m; m.time = t; l.append(m); }); }
void Inspector::removeMarker(const QString &id) { changeMarkers(QStringLiteral("Delete marker"), [x = QUuid(id)](auto &l) { l.removeIf([&](const auto &m) { return m.id == x; }); }); }
void Inspector::setMarkerTime(const QString &id, double t) { if (std::isfinite(t)) changeMarkers(QStringLiteral("Move marker"), [x = QUuid(id), t](auto &l) { for (auto &m : l) if (m.id == x) m.time = std::max(0.0, t); }); }
void Inspector::setMarkerName(const QString &id, const QString &n) { changeMarkers(QStringLiteral("Name marker"), [x = QUuid(id), n](auto &l) { for (auto &m : l) if (m.id == x) m.name = n; }); }
void Inspector::setMarkerCommand(const QUuid &id, const std::optional<Command> &c) { changeMarkers(QStringLiteral("Change marker"), [&](auto &l) { for (auto &m : l) if (m.id == id) m.command = c ? Boxed<Command>(*c) : Boxed<Command>(); }); }

MenuRows Inspector::presetMenu()
{
    if (!now) return {};
    const auto use = [this](const EffectPreset &p) { return MenuRow(p.name, [this, e = p.effects] { change([&](MediaItem &i) { i.editSettings([&](auto &o) { o.effects = e; }); }); }).on(now->settings().effects == p.effects); };
    MenuRows l;
    const auto own = engine->settings.presets();
    for (const auto &p : EffectPreset::builtIn()) l << use(p);
    if (!own.isEmpty()) l << MenuRow::line();
    for (const auto &p : own) l << use(p);
    l << MenuRow::line() << MenuRow::name(QStringLiteral("Save as preset…"), QStringLiteral("Preset name"), {}, [this, e = now->settings().effects](const QString &n) {
        auto all = engine->settings.presets();
        all.removeIf([&](const auto &p) { return p.name == n; });
        EffectPreset p; p.name = n; p.effects = e;
        engine->settings.setPresets(all + QList{p});
    }).when(!isPlain());
    MenuRows gone;
    for (const auto &p : own) { auto q = MenuRow::question(p.name, QStringLiteral("Delete the preset “%1”?").arg(p.name), {}, QStringLiteral("Delete preset"), [this, id = p.id] { auto all = engine->settings.presets(); all.removeIf([&](const auto &x) { return x.id == id; }); engine->settings.setPresets(all); }); q.danger = false; gone << q; }
    if (!own.isEmpty()) l << MenuRow::menu(QStringLiteral("Delete preset"), gone);
    return l;
}

} // namespace amvon::mediaui
