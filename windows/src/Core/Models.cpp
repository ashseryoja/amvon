#include "Models.h"
#include <cmath>

namespace amvon {
using json::makeCase;
using json::theCase;
using json::write;

QString title(OutputLayer l)
{
    switch (l) {
    case OutputLayer::Mask: return QStringLiteral("Mask");
    case OutputLayer::Timers: return QStringLiteral("Timers");
    case OutputLayer::Props: return QStringLiteral("Props");
    case OutputLayer::Announcements: return QStringLiteral("Announcements");
    case OutputLayer::Slide: return QStringLiteral("Slide");
    case OutputLayer::Media: return QStringLiteral("Media");
    case OutputLayer::VideoInput: return QStringLiteral("Video input");
    case OutputLayer::Audio: return QStringLiteral("Audio");
    }
    return {};
}
QString title(Transition::Kind k)
{
    using K = Transition::Kind;
    switch (k) {
    case K::Cut: return QStringLiteral("Cut");
    case K::Dissolve: return QStringLiteral("Dissolve");
    case K::FadeThroughBlack: return QStringLiteral("Fade through black");
    case K::SlideLeft: return QStringLiteral("Slide left");
    case K::SlideRight: return QStringLiteral("Slide right");
    case K::SlideUp: return QStringLiteral("Slide up");
    case K::SlideDown: return QStringLiteral("Slide down");
    case K::Zoom: return QStringLiteral("Zoom");
    case K::Wipe: return QStringLiteral("Wipe");
    }
    return {};
}

QJsonValue LayerSet::toJson() const { return write(list()); }
bool LayerSet::fromJson(const QJsonValue &j)
{
    QList<OutputLayer> l;
    if (!json::read(j, l)) return false;
    bits = 0;
    for (auto x : l) insert(x);
    return true;
}

QJsonValue PlaylistItem::Content::toJson() const
{
    switch (kind) {
    case Kind::Header: return makeCase("header", {{"_0", write(color)}});
    case Kind::Presentation: { QJsonObject o{{"path", path}}; if (arrangement) o.insert("arrangement", *arrangement); return makeCase("presentation", o); }
    case Kind::Media: return makeCase("media", {{"path", path}});
    case Kind::Placeholder: break;
    }
    return makeCase("placeholder");
}
bool PlaylistItem::Content::fromJson(const QJsonValue &j)
{
    const auto [name, o] = theCase(j);
    *this = {};
    if (name == u"header") { ProColor c; if (!json::read(o["_0"], c)) return false; *this = header(c); }
    else if (name == u"presentation") *this = presentation(o["path"].toString(), o["arrangement"].isString() ? std::optional(o["arrangement"].toString()) : std::nullopt);
    else if (name == u"media") *this = media(o["path"].toString());
    else return name == u"placeholder";
    return true;
}

MediaOptions MediaItem::settings() const
{
    MediaOptions o = options.value_or(MediaOptions());
    // Lists made elsewhere may carry bare times only. The identifier follows from the time, so it stays the same on every read.
    if (o.markers.isEmpty())
        for (double t : markers) {
            MediaMarker m;
            const QString bits = QStringLiteral("%1").arg(std::bit_cast<quint64>(t), 16, 16, QLatin1Char('0'));
            m.id = QUuid::fromString(QStringLiteral("A3100000-0000-4000-") + bits.left(4) + u'-' + bits.mid(4));
            m.time = t;
            o.markers.append(m);
        }
    return o;
}
void MediaItem::setSettings(const MediaOptions &o)
{
    options = o == MediaOptions() ? std::nullopt : std::optional(o);
    markers.clear();
    for (const auto &m : o.markers) markers.append(m.time);
}

std::optional<TimerSpec::Kind> TimerSpec::Kind::fromPro(const std::optional<WireMessage> &c)
{
    if (!c) return std::nullopt;
    if (const auto m = c->message(1)) return countdown(m->real(1).value_or(0));
    if (const auto m = c->message(2)) { // seconds, with AM = 0, PM = 1, 24-hour = 2
        const double t = m->real(1).value_or(0);
        switch (m->integer(2).value_or(0)) {
        case 0: return until(std::fmod(t, 43200));
        case 1: return until(std::fmod(t, 43200) + 43200);
        default: return until(t);
        }
    }
    if (const auto m = c->message(3)) return elapsed(m->real(1).value_or(0), m->boolean(3) ? std::optional(m->real(2).value_or(0)) : std::nullopt);
    return std::nullopt;
}
void TimerSpec::Kind::writePro(WireMessage &c) const
{
    switch (type) {
    case Type::Countdown: c.edit({1}, [&](WireMessage &m) { m.setReal(1, seconds); }); break;
    case Type::Until: c.edit({2}, [&](WireMessage &m) { m.setReal(1, seconds); m.setInt(2, 2); }); break;
    case Type::Elapsed: c.edit({3}, [&](WireMessage &m) { m.setReal(1, seconds == 0 ? std::nullopt : std::optional(seconds)); m.setReal(2, to); m.setBool(3, to.has_value()); }); break;
    }
}
QJsonValue TimerSpec::Kind::toJson() const
{
    switch (type) {
    case Type::Countdown: return makeCase("countdown", {{"seconds", seconds}});
    case Type::Until: return makeCase("until", {{"secondsFromMidnight", seconds}});
    case Type::Elapsed: break;
    }
    QJsonObject o{{"from", seconds}};
    if (to) o.insert("to", *to);
    return makeCase("elapsed", o);
}
bool TimerSpec::Kind::fromJson(const QJsonValue &j)
{
    const auto [name, o] = theCase(j);
    if (name == u"countdown") *this = countdown(o["seconds"].toDouble());
    else if (name == u"until") *this = until(o["secondsFromMidnight"].toDouble());
    else if (name == u"elapsed") *this = elapsed(o["from"].toDouble(), o["to"].isDouble() ? std::optional(o["to"].toDouble()) : std::nullopt);
    else return false;
    return true;
}

// MARK: Command

static Command of(Command::Kind k, const QUuid &id = {}) { Command c; c.kind = k; c.id = id; return c; }
Command Command::clear(OutputLayer l) { auto c = of(Kind::Clear); c.layer = l; return c; }
Command Command::clearAll() { return of(Kind::ClearAll); }
Command Command::clearGroup(const QUuid &id) { return of(Kind::ClearGroup, id); }
Command Command::look(const QUuid &id) { return of(Kind::Look, id); }
Command Command::stageLayout(const QUuid &screen, const QUuid &layout) { auto c = of(Kind::StageLayout, screen); c.layout = layout; return c; }
Command Command::macro(const QString &id, const QString &name) { auto c = of(Kind::Macro); c.text = id; c.name = name; return c; }
Command Command::timer(const QUuid &id, TimerCommand t) { auto c = of(Kind::Timer, id); c.timerCommand = t; return c; }
Command Command::showTimer(const QUuid &id, bool on) { auto c = of(Kind::ShowTimer, id); c.on = on; return c; }
Command Command::adjustTimer(const QUuid &id, double by) { auto c = of(Kind::AdjustTimer, id); c.by = by; return c; }
Command Command::prop(const QUuid &id, bool on) { auto c = of(Kind::Prop, id); c.on = on; return c; }
Command Command::media(const MediaItem &m) { auto c = of(Kind::Media); c.item = m; return c; }
Command Command::audio(const MediaItem &m) { auto c = of(Kind::Audio); c.item = m; return c; }
Command Command::videoInput(const QUuid &id) { return of(Kind::VideoInput, id); }
Command Command::slide(const QString &file, const QString &cue) { auto c = of(Kind::Slide); c.text = file; c.name = cue; return c; }
Command Command::nextSlide() { return of(Kind::NextSlide); }
Command Command::previousSlide() { return of(Kind::PreviousSlide); }
Command Command::timeline(const QString &file, bool play) { auto c = of(Kind::Timeline); c.text = file; c.on = play; return c; }
Command Command::record(bool on) { auto c = of(Kind::Record); c.on = on; return c; }
Command Command::midi(const QList<int> &bytes) { auto c = of(Kind::Midi); c.bytes = bytes; return c; }
Command Command::playlist(const QUuid &id, PlaylistCommand p) { auto c = of(Kind::Playlist, id); c.playlistCommand = p; return c; }

QJsonValue Command::toJson() const
{
    const QString i = amvon::text(id);
    switch (kind) {
    case Kind::Clear: return makeCase("clear", {{"_0", write(layer)}});
    case Kind::ClearAll: return makeCase("clearAll");
    case Kind::ClearGroup: return makeCase("clearGroup", {{"_0", i}});
    case Kind::Look: return makeCase("look", {{"_0", i}});
    case Kind::StageLayout: return makeCase("stageLayout", {{"screen", i}, {"layout", amvon::text(layout)}});
    case Kind::Macro: return makeCase("macro", {{"id", text}, {"name", name}});
    case Kind::Timer: return makeCase("timer", {{"_0", i}, {"_1", write(timerCommand)}});
    case Kind::ShowTimer: return makeCase("showTimer", {{"_0", i}, {"on", on}});
    case Kind::AdjustTimer: return makeCase("adjustTimer", {{"_0", i}, {"by", by}});
    case Kind::Prop: return makeCase("prop", {{"_0", i}, {"on", on}});
    case Kind::Media: return makeCase("media", {{"_0", write(item)}});
    case Kind::Audio: return makeCase("audio", {{"_0", write(item)}});
    case Kind::VideoInput: return makeCase("videoInput", {{"_0", i}});
    case Kind::Slide: return makeCase("slide", {{"presentation", text}, {"cue", name}});
    case Kind::NextSlide: return makeCase("nextSlide");
    case Kind::PreviousSlide: return makeCase("previousSlide");
    case Kind::Timeline: return makeCase("timeline", {{"presentation", text}, {"play", on}});
    case Kind::Record: return makeCase("record", {{"_0", on}});
    case Kind::Midi: return makeCase("midi", {{"_0", write(bytes)}});
    case Kind::Playlist: return makeCase("playlist", {{"_0", i}, {"_1", write(playlistCommand)}});
    case Kind::Message: return makeCase("message", {{"_0", i}, {"tokens", tokens}});
    case Kind::HideMessage: return makeCase("hideMessage", {{"_0", i}});
    case Kind::StageMessage: return makeCase("stageMessage", {{"_0", text}});
    }
    return {};
}
bool Command::fromJson(const QJsonValue &j)
{
    const auto [n, o] = theCase(j);
    const QJsonValue first = o["_0"];

    auto identified = [&](Kind k) { *this = of(k); return json::read(first, id); };
    auto item = [&](Kind k) { MediaItem m; if (!json::read(first, m)) return false; *this = of(k); this->item = m; return true; };
    if (n == u"clear") { *this = of(Kind::Clear); return json::read(first, layer); }
    if (n == u"clearAll") { *this = clearAll(); return true; }
    if (n == u"clearGroup") return identified(Kind::ClearGroup);
    if (n == u"look") return identified(Kind::Look);
    if (n == u"stageLayout") { *this = of(Kind::StageLayout); return json::read(o["screen"], id) && json::read(o["layout"], layout); }
    if (n == u"macro") { *this = macro(o["id"].toString(), o["name"].toString()); return true; }
    if (n == u"timer") return identified(Kind::Timer) && json::read(o["_1"], timerCommand);
    if (n == u"showTimer") { const bool ok = identified(Kind::ShowTimer); on = o["on"].toBool(); return ok; }
    if (n == u"adjustTimer") { const bool ok = identified(Kind::AdjustTimer); by = o["by"].toDouble(); return ok; }
    if (n == u"prop") { const bool ok = identified(Kind::Prop); on = o["on"].toBool(); return ok; }
    if (n == u"media") return item(Kind::Media);
    if (n == u"audio") return item(Kind::Audio);
    if (n == u"videoInput") return identified(Kind::VideoInput);
    if (n == u"slide") { *this = slide(o["presentation"].toString(), o["cue"].toString()); return true; }
    if (n == u"nextSlide") { *this = nextSlide(); return true; }
    if (n == u"previousSlide") { *this = previousSlide(); return true; }
    if (n == u"timeline") { *this = timeline(o["presentation"].toString(), o["play"].toBool()); return true; }
    if (n == u"record") { *this = record(first.toBool()); return true; }
    if (n == u"midi") { *this = of(Kind::Midi); return json::read(first, bytes); }
    if (n == u"playlist") return identified(Kind::Playlist) && json::read(o["_1"], playlistCommand);
    if (n == u"message") { const bool ok = identified(Kind::Message); tokens = o["tokens"].toObject(); return ok; }
    if (n == u"hideMessage") return identified(Kind::HideMessage);
    if (n == u"stageMessage") { *this = of(Kind::StageMessage); text = first.toString(); return true; }
    return false;
}

// MARK: Screens

QJsonValue OutputTarget::Kind::toJson() const
{
    switch (type) {
    case Type::None: break;
    case Type::Display: return makeCase("display", {{"id", qint64(display)}, {"name", name}});
    case Type::Window: return makeCase("window");
    case Type::NDI: return makeCase("ndi", {{"name", name}});
    case Type::Syphon: return makeCase("syphon", {{"name", name}});
    }
    return makeCase("none");
}
bool OutputTarget::Kind::fromJson(const QJsonValue &j)
{
    const auto [n, o] = theCase(j);
    *this = {};
    name = o["name"].toString();
    if (n == u"display") { type = Type::Display; display = quint32(o["id"].toInteger()); }
    else if (n == u"window") type = Type::Window;
    else if (n == u"ndi") type = Type::NDI;
    else if (n == u"syphon") type = Type::Syphon;
    else return n == u"none";
    return true;
}
QJsonValue ScreenSpec::Arrangement::toJson() const
{
    switch (type) {
    case Type::Single: break;
    case Type::Mirror: return makeCase("mirror");
    case Type::Grid: return makeCase("grid", {{"rows", rows}, {"columns", columns}});
    case Type::EdgeBlend: return makeCase("edgeBlend", {{"overlap", overlap}});
    }
    return makeCase("single");
}
bool ScreenSpec::Arrangement::fromJson(const QJsonValue &j)
{
    const auto [n, o] = theCase(j);
    *this = {};
    if (n == u"mirror") type = Type::Mirror;
    else if (n == u"grid") { type = Type::Grid; rows = qMax(1, o["rows"].toInt()); columns = qMax(1, o["columns"].toInt()); }
    else if (n == u"edgeBlend") { type = Type::EdgeBlend; overlap = o["overlap"].toDouble(); }
    else return n == u"single";
    return true;
}
static const char *const stageNames[] = {"text", "currentSlideText", "nextSlideText", "currentSlideImage", "nextSlideImage", "currentNotes", "nextNotes", "clock", "timer", "videoCountdown", "audioCountdown", "stageMessage", "screenPreview", "groupName", "slideCount", "presentationName", "chordChart", "timecode", "captureStatus"};
QJsonValue StageLayoutSpec::Content::toJson() const
{
    QJsonObject o;
    if (type == Type::Text) o.insert("_0", text);
    if (type == Type::Timer || type == Type::ScreenPreview) o.insert("_0", amvon::text(id));
    return makeCase(stageNames[int(type)], o);
}
bool StageLayoutSpec::Content::fromJson(const QJsonValue &j)
{
    const auto [n, o] = theCase(j);
    *this = {};
    for (int i = 0; i < int(std::size(stageNames)); ++i)
        if (n == QLatin1String(stageNames[i])) {
            type = Type(i);
            if (type == Type::Text) text = o["_0"].toString();
            return type == Type::Timer || type == Type::ScreenPreview ? json::read(o["_0"], id) : true;
        }
    return false;
}

} // namespace amvon
