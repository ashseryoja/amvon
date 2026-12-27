#include "SlideActions.h"
#include "Feature.h"
#include <QFileInfo>

namespace amvon {
static WireMessage orEmpty(const std::optional<WireMessage> &m) { return m.value_or(WireMessage()); }
static std::optional<double> unlessNought(double v) { return v == 0 ? std::nullopt : std::optional(v); }

ProReference ProReference::from(const WireMessage &m) { return {orEmpty(m.message(1)).string(1).value_or(QString()), m.string(2).value_or(QString())}; }
WireMessage ProReference::raw() const { WireMessage m; m.setMessage(1, uuidMessage(id)); m.setString(2, name); return m; }

std::optional<QString> ProKey::name(int code)
{
    if (code >= 1 && code <= 26) return QString(QChar(64 + code));
    if (code >= 27 && code <= 36) return QString::number(code - 27);
    return std::nullopt;
}
std::optional<int> ProKey::code(const QString &name)
{
    if (name.size() != 1) return std::nullopt;
    const int c = name.toUpper().at(0).unicode();
    if (c >= 65 && c <= 90) return c - 64;
    if (c >= 48 && c <= 57) return c - 21;
    return std::nullopt;
}

// MARK: Labels, keys, advance

std::optional<ProLabel> ProAction::label() const
{
    const auto m = raw.message(3);
    if (!m) return std::nullopt;
    const auto c = m->message(3);
    return ProLabel{m->string(2).value_or(QString()), c ? std::optional(ProColor(*c)) : std::nullopt};
}
void ProAction::setLabel(const std::optional<ProLabel> &v)
{
    if (!v) { raw.remove(3); return; }
    WireMessage m;
    m.setString(2, v->text);
    if (v->color) m.setMessage(3, v->color->raw());
    raw.setMessage(3, m);
}
std::optional<ProReference> ProAction::reference() const
{
    std::pair<int, int> path;
    switch (typeCode()) {
    case Look: path = {37, 1}; break;
    case Timer: path = {25, 4}; break;
    case Prop: path = {28, 3}; break;
    case Message: path = {30, 1}; break;
    case Macro: path = {40, 1}; break;
    case ClearGroup: path = {41, 1}; break;
    default: return std::nullopt;
    }
    const auto m = raw.at({path.first, path.second});
    return m ? std::optional(ProReference::from(*m)) : std::nullopt;
}
std::optional<ProLabel> ProCue::label() const { for (const auto &a : actions()) if (a.is(ProAction::Slide)) return a.label(); return std::nullopt; }
void ProCue::setLabel(const std::optional<ProLabel> &v) { auto l = actions(); for (auto &a : l) if (a.is(ProAction::Slide)) { a.setLabel(v); setActions(l); return; } }
std::optional<int> ProCue::hotKey() const { const auto k = orEmpty(raw.message(8)).integer(1); return k && *k ? std::optional(int(*k)) : std::nullopt; }
void ProCue::setHotKey(std::optional<int> v) { if (!v && !raw.has(8)) return; raw.edit({8}, [&](WireMessage &m) { m.setInt(1, v ? std::optional<qint64>(*v) : std::nullopt); }); }
std::optional<ProAdvance> ProCue::advance() const
{
    const auto t = raw.integer(3).value_or(0);
    if (raw.integer(5) != 3 || (t != 1 && t != 4)) return std::nullopt;
    return ProAdvance{ProAdvance::Target(t), raw.real(13).value_or(0)};
}
void ProCue::setAdvance(const std::optional<ProAdvance> &v)
{
    if (v == advance()) return;
    raw.setInt(3, v ? std::optional<qint64>(int(v->target)) : std::nullopt);
    raw.remove(4);
    raw.setInt(5, v ? 3 : 1);
    raw.setReal(13, v ? std::optional(v->seconds) : std::nullopt);
}

namespace actions {

bool setsTransition(const std::optional<WireMessage> &record)
{
    const auto effect = record ? record->message(3) : std::nullopt;
    return effect && (effect->boolean(2) || effect->string(4).value_or(QString()).toUpper() == u"AB29D07B-E9E2-4E0A-93BD-AD3EA58120FA");
}
void addMissingTimer(const ProAction &a, Workspace &ws)
{
    const auto r = a.reference();
    if (!a.is(ProAction::Timer) || !r || r->name.isEmpty() || r->find(ws.timers.items())) return;
    const auto c = a.raw.at({25, 10});
    const auto k = TimerSpec::Kind::fromPro(c);
    if (!k) return;
    TimerSpec t;
    t.name = r->name;
    t.kind = *k;
    if (const auto id = QUuid::fromString(r->id); !id.isNull()) t.id = id;
    t.allowsOverrun = c->boolean(4);
    ws.timers.edit([&](auto &l) { l.append(t); });
}
QList<Command> commands(const ProAction &a, AppContext &context)
{
    auto &ws = *context.workspace();
    const auto r = a.reference();
    using T = Command::TimerCommand;
    switch (a.typeCode()) {
    case ProAction::Macro: return r ? QList{Command::macro(r->id, r->name)} : QList<Command>{};
    case ProAction::Media: {
        const auto m = a.media();
        auto item = m ? context.mediaItem(*m) : std::nullopt;
        if (!item) return {};
        readMedia(a, *item);
        return {item->kind == MediaItem::Kind::Audio ? Command::audio(*item) : Command::media(*item)};
    }
    case ProAction::Clear: {
        const auto m = orEmpty(a.raw.message(26));
        if (m.integer(4) == 1) return {Command::clear(OutputLayer::Announcements)};
        switch (m.integer(2).value_or(0)) {
        case 0: return {Command::clearAll()};
        case 1: case 8: return {Command::clear(OutputLayer::Audio)};
        case 2: return {Command::clear(OutputLayer::Media)};
        case 3: return {Command::clear(OutputLayer::VideoInput)};
        case 4: return {Command::clear(OutputLayer::Props)};
        case 5: return {Command::clear(OutputLayer::Slide)};
        case 7: return {Command::clear(OutputLayer::Timers)};
        default: return {};
        }
    }
    case ProAction::ClearGroup: { const auto *g = r ? r->find(ws.clearGroups.items()) : nullptr; return g ? QList{Command::clearGroup(g->id)} : QList<Command>{}; }
    case ProAction::Look: { const auto *l = r ? r->find(ws.looks.items()) : nullptr; return l ? QList{Command::look(l->id)} : QList<Command>{}; }
    case ProAction::Timer: {
        const auto *t = r ? r->find(ws.timers.items()) : nullptr;
        if (!t) return {};
        const auto m = orEmpty(a.raw.message(25));
        const auto what = m.integer(2).value_or(0);
        if (what == 5) return {Command::adjustTimer(t->id, m.real(11).value_or(0))};
        const QList<QList<T>> steps{{T::Start}, {T::Stop}, {T::Reset}, {T::Reset, T::Start}, {T::Stop, T::Reset}};
        QList<Command> l;
        if (what >= 0 && what < steps.size()) for (T s : steps[what]) l.append(Command::timer(t->id, s));
        return l;
    }
    case ProAction::Prop: { const auto *p = r ? r->find(ws.props.items()) : nullptr; return p ? QList{Command::prop(p->id, !orEmpty(a.raw.message(28)).has(5))} : QList<Command>{}; }
    case ProAction::Stage: {
        QList<Command> l;
        QList<ScreenSpec> stages;
        for (const auto &s : ws.screens.items()) if (s.isStage) stages.append(s);
        for (const auto &x : a.stageAssignments()) {
            const auto *s = ProReference{x.screenID, x.screenName}.find(stages);
            const auto *y = ProReference{x.layoutID, x.layoutName}.find(ws.stageLayouts.items());
            if (s && y) l.append(Command::stageLayout(s->id, y->id));
        }
        return l;
    }
    default: return {};
    }
}
std::optional<ProAction> action(const Command &c, const Workspace &ws)
{
    using K = Command::Kind;
    auto make = [](ProAction::Kind kind, std::initializer_list<int> path, const ProReference &r) { ProAction a(kind, r.name); a.raw.edit(path, [&](WireMessage &m) { m = r.raw(); }); return a; };
    auto ref = [&](const auto &list, const QUuid &id) -> std::optional<ProReference> { for (const auto &x : list) if (x.id == id) return ProReference{text(id), x.name}; return std::nullopt; };
    switch (c.kind) {
    case K::Macro: {
        QString name = c.name;
        for (const auto &m : ws.macros.items()) if (m.id == c.text) name = m.name;
        return make(ProAction::Macro, {40, 1}, {c.text, name});
    }
    case K::ClearAll: { ProAction a(ProAction::Clear, QStringLiteral("Clear all")); a.raw.setMessage(26, WireMessage()); return a; }
    case K::Clear: {
        int target = 0;
        switch (c.layer) {
        case OutputLayer::Audio: target = 1; break;
        case OutputLayer::Media: target = 2; break;
        case OutputLayer::VideoInput: target = 3; break;
        case OutputLayer::Props: target = 4; break;
        case OutputLayer::Slide: case OutputLayer::Announcements: target = 5; break;
        case OutputLayer::Timers: target = 7; break;
        case OutputLayer::Mask: return std::nullopt;
        }
        ProAction a(ProAction::Clear, QStringLiteral("Clear ") + title(c.layer).toLower());
        a.raw.edit({26}, [&](WireMessage &m) { m.setInt(2, target); if (c.layer == OutputLayer::Announcements) m.setInt(4, 1); });
        return a;
    }
    case K::ClearGroup: { const auto r = ref(ws.clearGroups.items(), c.id); return r ? std::optional(make(ProAction::ClearGroup, {41, 1}, *r)) : std::nullopt; }
    case K::Look: { const auto r = ref(ws.looks.items(), c.id); return r ? std::optional(make(ProAction::Look, {37, 1}, *r)) : std::nullopt; }
    case K::Timer: case K::AdjustTimer: {
        const auto r = ref(ws.timers.items(), c.id);
        const auto *spec = ws.timers.find(c.id);
        if (!r || !spec) return std::nullopt;
        auto a = make(ProAction::Timer, {25, 4}, *r);
        a.raw.edit({25}, [&](WireMessage &t) {
            if (c.kind == K::AdjustTimer) { t.setInt(2, 5); t.setReal(11, c.by); }
            else t.setInt(2, c.timerCommand == Command::TimerCommand::Start ? std::nullopt : std::optional<qint64>(c.timerCommand == Command::TimerCommand::Stop ? 1 : 2));
            t.edit({10}, [&](WireMessage &m) { spec->kind.writePro(m); m.setBool(4, spec->allowsOverrun); });
        });
        return a;
    }
    case K::Prop: {
        const auto r = ref(ws.props.items(), c.id);
        if (!r) return std::nullopt;
        auto a = make(ProAction::Prop, {28, 3}, *r);
        a.raw.edit({28}, [&](WireMessage &m) { m.setMessage(c.on ? 4 : 5, WireMessage()); });
        return a;
    }
    case K::StageLayout: {
        const auto s = ref(ws.screens.items(), c.id), l = ref(ws.stageLayouts.items(), c.layout);
        if (!s || !l) return std::nullopt;
        ProAction a(ProAction::Stage, l->name);
        WireMessage m;
        m.setMessage(1, s->raw());
        m.setMessage(2, l->raw());
        a.raw.edit({27}, [&](WireMessage &t) { t.setMessages(4, {m}); });
        return a;
    }
    case K::Media: case K::Audio: return c.item && c.item->kind != MediaItem::Kind::Input ? std::optional(startMedia(*c.item)) : std::nullopt;
    default: return std::nullopt;
    }
}
static int scale(MediaScaling s) { return s == MediaScaling::Fill ? 1 : s == MediaScaling::Stretch ? 2 : 0; }
ProAction startMedia(const MediaItem &item, const ProSize &size)
{
    using K = MediaItem::Kind;
    ProAction a(ProAction::Media);
    ProMedia m(QUrl::fromLocalFile(item.path), item.kind == K::Audio ? ProMedia::Content::Audio : item.kind == K::Video ? ProMedia::Content::Video : ProMedia::Content::Image, size);
    const bool loops = item.playback == PlaybackMode::Loop && item.kind == K::Video, blurred = item.scaling == MediaScaling::FitWithBlur;
    switch (item.kind) {
    case K::Image: m.raw.edit({5, 1}, [&](WireMessage &d) { d.setInt(1, scale(item.scaling)); d.setBool(16, blurred); }); break;
    case K::Video:
        m.raw.edit({6, 1}, [&](WireMessage &d) { d.setInt(1, scale(item.scaling)); d.setBool(16, blurred); });
        m.raw.edit({6, 2}, [&](WireMessage &d) { d.setReal(1, item.volume); });
        m.raw.edit({6, 3}, [&](WireMessage &d) { d.setReal(1, 1); d.setReal(2, unlessNought(item.inPoint)); d.setReal(3, item.outPoint); d.setInt(12, loops ? std::optional<qint64>(1) : std::nullopt); });
        break;
    default:
        m.raw.edit({4, 1}, [&](WireMessage &d) { d.setReal(1, item.volume); });
        m.raw.edit({4, 2}, [&](WireMessage &d) { d.setReal(1, 1); });
    }
    a.setMedia(m);
    a.raw.edit({20}, [&](WireMessage &d) { d.setMessage(item.kind == K::Audio ? 8 : item.kind == K::Video ? 7 : 6, WireMessage()); if (item.isForeground) d.setInt(10, 1); });
    return a;
}
std::optional<MediaItem> mediaItem(const ProAction &a)
{
    const auto m = a.media();
    const auto u = m ? m->url() : std::nullopt;
    if (!u) return std::nullopt;
    const QString path = u->isLocalFile() ? u->toLocalFile() : u->toString();
    MediaItem i(QFileInfo(path).completeBaseName(), path, m->content() == ProMedia::Content::Audio ? MediaItem::Kind::Audio : m->content() == ProMedia::Content::Video ? MediaItem::Kind::Video : MediaItem::Kind::Image);
    readMedia(a, i);
    return i;
}
void readMedia(const ProAction &a, MediaItem &item)
{
    const auto m = a.media();
    if (!m) return;
    const auto content = m->content();
    const bool audio = content == ProMedia::Content::Audio, video = content == ProMedia::Content::Video;
    item.isForeground = orEmpty(a.raw.message(20)).integer(10) == 1;
    const int kind = audio ? 4 : video ? 6 : 5;
    if (const auto d = m->raw.at({kind, audio ? 0 : 1})) { const auto s = d->integer(1).value_or(0); item.scaling = d->boolean(16) ? MediaScaling::FitWithBlur : s == 1 ? MediaScaling::Fill : s == 2 ? MediaScaling::Stretch : MediaScaling::Fit; }
    if (!audio && !video) return;
    item.volume = orEmpty(m->raw.at({kind, audio ? 1 : 2})).real(1).value_or(1);
    const auto t = orEmpty(m->raw.at({kind, audio ? 2 : 3}));
    const auto mode = t.integer(12).value_or(0), count = t.integer(14).value_or(0);
    item.playback = mode == 0 ? PlaybackMode::Stop : PlaybackMode::Loop;
    if (mode == 2 && count > 0) item.editSettings([&](MediaOptions &o) { o.loopCount = int(count); });
    // Sounds of slides play once unless the slide says otherwise, which the options record.
    else if (mode != 0 && audio) item.options = item.settings();
    if (video) { const auto end = orEmpty(m->raw.at({6, 4})).integer(4).value_or(0); if (end == 2 || end == 4) item.editSettings([](MediaOptions &o) { o.clearsAtEnd = true; }); }
    item.inPoint = t.real(2).value_or(0);
    if (const auto end = t.real(3); end && *end > item.inPoint && std::abs(*end - a.raw.real(8).value_or(0)) > 0.05) item.outPoint = end;
}
void writeMediaChoices(ProAction &a, const MediaItem &item)
{
    auto m = a.media();
    const auto old = mediaItem(a);
    if (!m || !old) return;
    const WireMessage before = m->raw;
    const auto content = m->content();
    const bool audio = content == ProMedia::Content::Audio, video = content == ProMedia::Content::Video;
    const int kind = audio ? 4 : video ? 6 : 5;
    if (!audio && item.scaling != old->scaling)
        m->raw.edit({kind, 1}, [&](WireMessage &d) { const int s = scale(item.scaling); d.setInt(1, s ? std::optional<qint64>(s) : std::nullopt); d.setBool(16, item.scaling == MediaScaling::FitWithBlur); });
    auto count = [](const MediaItem &i) { return i.playback == PlaybackMode::Loop ? i.settings().loopCount : std::nullopt; };
    const auto end = mediaEnd(item);
    const auto n = count(item);
    if ((audio || video) && (end != mediaEnd(*old) || n != count(*old))) {
        m->raw.edit({kind, audio ? 2 : 3}, [&](WireMessage &d) { d.setInt(12, end != MediaEnd::Loop ? std::nullopt : std::optional<qint64>(n ? 2 : 1)); d.setInt(14, n ? std::optional<qint64>(*n) : std::nullopt); });
        if (video) m->raw.edit({6, 4}, [&](WireMessage &d) { d.setInt(4, end == MediaEnd::Clear ? std::optional<qint64>(2) : std::nullopt); });
    }
    if (!(m->raw == before)) a.setMedia(m);
}

} // namespace actions

// MARK: Choices for media

QString title(MediaScaling s)
{
    switch (s) {
    case MediaScaling::Fit: return QStringLiteral("Scale to fit");
    case MediaScaling::Fill: return QStringLiteral("Scale to fill");
    case MediaScaling::Stretch: return QStringLiteral("Stretch to fill");
    case MediaScaling::FitWithBlur: return QStringLiteral("Fit, blurred edges");
    }
    return {};
}
MediaEnd mediaEnd(const MediaItem &i)
{
    switch (i.playback) {
    case PlaybackMode::Next: return MediaEnd::Next;
    case PlaybackMode::Loop: return i.kind == MediaItem::Kind::Image ? MediaEnd::Hold : MediaEnd::Loop;
    case PlaybackMode::Stop: break;
    }
    return i.kind == MediaItem::Kind::Video && i.settings().clearsAtEnd ? MediaEnd::Clear : MediaEnd::Hold;
}
QList<MediaEnd> mediaEndChoices(MediaItem::Kind k, bool inList)
{
    QList<MediaEnd> all;
    switch (k) {
    case MediaItem::Kind::Video: all = {MediaEnd::Loop, MediaEnd::Hold, MediaEnd::Clear, MediaEnd::Next}; break;
    case MediaItem::Kind::Audio: all = {MediaEnd::Loop, MediaEnd::Hold, MediaEnd::Next}; break;
    case MediaItem::Kind::Image: all = {MediaEnd::Hold, MediaEnd::Next}; break;
    case MediaItem::Kind::Input: break;
    }
    if (inList) return all;
    if (k == MediaItem::Kind::Image) return {};
    all.removeAll(MediaEnd::Next);
    return all;
}
QString title(MediaEnd e, const MediaItem &i)
{
    const bool image = i.kind == MediaItem::Kind::Image;
    switch (e) {
    case MediaEnd::Loop: return QStringLiteral("Loop endlessly");
    case MediaEnd::Hold: return image ? QStringLiteral("Stay on screen") : i.kind == MediaItem::Kind::Audio ? QStringLiteral("Play once") : QStringLiteral("Play once and hold");
    case MediaEnd::Clear: return QStringLiteral("Play once and clear");
    case MediaEnd::Next: return image ? QStringLiteral("Next one after %1 s").arg(i.settings().stillDuration.value_or(10)) : QStringLiteral("Play the next one");
    }
    return {};
}
void apply(MediaEnd e, MediaItem &i)
{
    switch (e) {
    case MediaEnd::Loop: i.playback = PlaybackMode::Loop; if (i.settings().loopCount) i.editSettings([](MediaOptions &o) { o.loopCount.reset(); }); break;
    case MediaEnd::Hold: i.playback = i.kind == MediaItem::Kind::Image ? PlaybackMode::Loop : PlaybackMode::Stop; if (i.settings().clearsAtEnd) i.editSettings([](MediaOptions &o) { o.clearsAtEnd = false; }); break;
    case MediaEnd::Clear: i.playback = PlaybackMode::Stop; i.editSettings([](MediaOptions &o) { o.clearsAtEnd = true; }); break;
    case MediaEnd::Next: i.playback = PlaybackMode::Next; break;
    }
}

} // namespace amvon
