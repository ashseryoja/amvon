#include "RemoteActions.h"
#include "Automation/Network/Catalog.h"
#include <algorithm>
#include <cmath>

namespace amvon {

namespace {

ActionError missing(const char *what) { return {404, QStringLiteral("There is no such ") + QString::fromLatin1(what)}; }
ActionError bad(const char *why) { return {400, QString::fromUtf8(why)}; }

QString text(const QJsonObject &o, const char *key)
{
    const QString s = o.value(QLatin1StringView(key)).toString();
    if (s.isEmpty()) throw ActionError{400, QStringLiteral("“%1” is missing").arg(QLatin1StringView(key))};
    return s;
}
/// A whole number, or nothing.
std::optional<int> whole(const QJsonValue &v)
{
    const double d = v.toDouble(NAN);
    return std::isfinite(d) && d == std::floor(d) && std::abs(d) < 1e9 ? std::optional(int(d)) : std::nullopt;
}
/// True and false, also written as 1 and 0.
std::optional<bool> yes(const QJsonValue &v)
{
    if (v.isBool()) return v.toBool();
    if (v.isDouble() && (v.toDouble() == 0 || v.toDouble() == 1)) return v.toDouble() == 1;
    return std::nullopt;
}
QString idText(const QString &s) { return s; }
QString idText(const QUuid &s) { return amvon::text(s); }
/// By `id`, or by `name` for controllers set up by hand.
template<class T> T find(const QJsonObject &o, const QList<T> &items, const char *what)
{
    if (const auto i = o.value(QStringLiteral("id")); i.isString()) {
        for (const auto &x : items) if (idText(x.id).compare(i.toString(), Qt::CaseInsensitive) == 0) return x;
        throw missing(what);
    }
    const QString n = text(o, "name");
    for (const auto &x : items) if (x.name.compare(n, Qt::CaseInsensitive) == 0) return x;
    throw missing(what);
}

} // namespace

std::optional<OutputLayer> RemoteActions::layer(const QString &name) { return name == QStringLiteral("timers") ? OutputLayer::Timers : json::named<OutputLayer>(name); }
QString RemoteActions::name(OutputLayer l) { return l == OutputLayer::Timers ? QStringLiteral("timers") : json::name(l); }
void RemoteActions::command(const Command &c, const char *failure) { if (!context->commands()->run(c)) throw ActionError{409, QString::fromLatin1(failure)}; }

void RemoteActions::run(const QJsonObject &o)
{
    const auto word = o.value(QStringLiteral("action"));
    if (!word.isString()) throw bad("Say which action to run");
    const QString action = word.toString();
    const auto is = [&](const char *a) { return action == QLatin1StringView(a); };
    auto *ws = context->workspace();
    const auto show = [&](PresentationDocument *d, const QString &cue, std::optional<int> position) { if (!context->commands()->show(cue, d, position)) throw ActionError{409, QStringLiteral("This slide is turned off")}; };

    if (is("next")) command(Command::nextSlide(), "There is no next slide");
    else if (is("previous")) command(Command::previousSlide(), "There is no previous slide");
    else if (is("trigger")) {
        auto *d = catalog->document(text(o, "presentation"));
        const auto &steps = d->content().sequence();
        const auto position = whole(o.value(QStringLiteral("position")));
        QString cue = o.value(QStringLiteral("slide")).toString();
        if (cue.isEmpty()) {
            if (position && (*position < 0 || *position >= steps.size())) throw missing("slide");
            if (steps.isEmpty()) throw missing("slide");
            cue = steps[position.value_or(0)].cue.id();
        }
        if (std::none_of(steps.begin(), steps.end(), [&](const auto &s) { return s.cue.id() == cue; })) throw missing("slide");
        show(d, cue, position);
    } else if (is("slideNumber")) {
        auto *d = context->live()->slideDocument().isEmpty() ? nullptr : context->documents()->document(context->live()->slideDocument());
        if (!d) d = context->documents()->current();
        if (!d) throw ActionError{409, QStringLiteral("No presentation is open")};
        const auto steps = d->content().sequence();
        const int i = whole(o.value(QStringLiteral("number"))).value_or(0) - 1;
        if (i < 0 || i >= steps.size()) throw missing("slide");
        show(d, steps[i].cue.id(), i);
    } else if (is("clear")) {
        const auto l = layer(text(o, "layer"));
        if (!l || *l == OutputLayer::Mask) throw missing("layer");
        command(Command::clear(*l));
    } else if (is("clearAll")) command(Command::clearAll());
    else if (is("look")) command(Command::look(find(o, ws->looks.items(), "look").id));
    else if (is("macro")) { const auto m = find(o, ws->macros.items(), "macro"); command(Command::macro(m.id, m.name)); }
    else if (is("timer")) {
        const QString what = text(o, "do");
        const auto id = find(o, ws->timers.items(), "timer").id;
        if (const auto c = json::named<Command::TimerCommand>(what)) command(Command::timer(id, *c));
        else if (what == QStringLiteral("show") || what == QStringLiteral("hide")) command(Command::showTimer(id, what == QStringLiteral("show")));
        else throw bad("Use start, stop, reset, show or hide");
    } else if (is("prop")) {
        const auto p = find(o, ws->props.items(), "prop");
        command(Command::prop(p.id, yes(o.value(QStringLiteral("on"))).value_or(!context->live()->props().contains(p.id))));
    } else if (is("stageLayout")) {
        const auto l = find(o, ws->stageLayouts.items(), "stage layout");
        const auto wanted = o.value(QStringLiteral("screen"));
        const auto &screens = ws->screens.items();
        const auto s = std::find_if(screens.begin(), screens.end(), [&](const auto &x) { return x.isStage && (!wanted.isString() || amvon::text(x.id).compare(wanted.toString(), Qt::CaseInsensitive) == 0 || x.name == wanted.toString()); });
        if (s == screens.end()) throw missing("stage screen");
        command(Command::stageLayout(s->id, l.id));
    } else if (is("media") || is("audio")) {
        const bool audio = is("audio");
        QList<MediaItem> items;
        for (const auto &p : ws->media.items()) if (p.isAudio == audio) items += p.items;
        const auto m = find(o, items, audio ? "audio" : "media");
        command(audio ? Command::audio(m) : Command::media(m));
    } else if (is("playlist")) {
        QList<MediaPlaylist> lists;
        for (const auto &p : ws->media.items()) if (p.dj) lists.append(p);
        const auto p = find(o, lists, "DJ playlist");
        command(Command::playlist(p.id, yes(o.value(QStringLiteral("press"))) == true ? Command::PlaylistCommand::Press : Command::PlaylistCommand::Play));
    } else if (is("transport")) {
        const auto l = json::named<OutputLayer>(text(o, "layer"));
        if (l != OutputLayer::Media && l != OutputLayer::Audio) throw bad("Use the media or audio layer");
        const auto v = o.value(QStringLiteral("seconds"));
        const std::optional<double> seconds = v.isDouble() && std::isfinite(v.toDouble()) ? std::optional(v.toDouble()) : std::nullopt;
        const QString what = text(o, "do");
        PlaybackAction a;
        using K = PlaybackAction::Kind;
        if (what == QStringLiteral("play")) a.kind = K::Play;
        else if (what == QStringLiteral("pause")) a.kind = K::Pause;
        else if (what == QStringLiteral("toggle")) a.kind = K::Toggle;
        else if (what == QStringLiteral("seek")) { if (!seconds || *seconds < 0) throw bad("Say where to go in seconds"); a = {K::Seek, *seconds}; }
        else if (what == QStringLiteral("skip")) { if (!seconds) throw bad("Say how far to go in seconds"); a = {K::Skip, *seconds}; }
        else throw bad("Use play, pause, toggle, seek or skip");
        if (!context->playback || !context->playback->perform(a, *l)) throw ActionError{409, QStringLiteral("Nothing is playing on this layer")};
    } else if (is("timeline")) command(Command::timeline(catalog->document(text(o, "presentation"))->path(), yes(o.value(QStringLiteral("play"))).value_or(true)), "This presentation has no timeline");
    else if (is("record")) command(Command::record(yes(o.value(QStringLiteral("on"))).value_or(!context->live()->isRecording())), "Recording is not available");
    else throw ActionError{400, QStringLiteral("Unknown action “%1”").arg(action.left(40))};
}

} // namespace amvon
