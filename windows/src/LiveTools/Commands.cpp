#include "Commands.h"
#include "Problems.h"
#include "TimerMath.h"
#include <QFileInfo>

namespace amvon::commands {

using K = Command::Kind;

const QList<Group> &groups()
{
    static const QList<Group> l{{"Slides", {Kind::Slide, Kind::NextSlide, Kind::PreviousSlide, Kind::Timeline}}, {"Media", {Kind::Media, Kind::Audio, Kind::Playlist, Kind::VideoInput, Kind::Record}},
                                {"Timers and props", {Kind::ShowTimer, Kind::Timer, Kind::AdjustTimer, Kind::Prop}}, {"Screens", {Kind::Look, Kind::StageLayout}}, {"Clear", {Kind::Clear, Kind::ClearAll}}, {"Control", {Kind::Macro, Kind::Midi}}};
    return l;
}
Kind kind(const Command &c)
{
    switch (c.kind) {
    case K::Clear: return Kind::Clear;
    case K::ClearAll: return Kind::ClearAll;
    case K::ClearGroup: return Kind::ClearGroup;
    case K::Look: return Kind::Look;
    case K::StageLayout: return Kind::StageLayout;
    case K::Macro: return Kind::Macro;
    case K::Timer: return Kind::Timer;
    case K::ShowTimer: return Kind::ShowTimer;
    case K::AdjustTimer: return Kind::AdjustTimer;
    case K::Prop: return Kind::Prop;
    case K::Media: return Kind::Media;
    case K::Audio: return Kind::Audio;
    case K::Playlist: return Kind::Playlist;
    case K::VideoInput: return Kind::VideoInput;
    case K::Slide: return Kind::Slide;
    case K::NextSlide: return Kind::NextSlide;
    case K::PreviousSlide: return Kind::PreviousSlide;
    case K::Timeline: return Kind::Timeline;
    case K::Record: return Kind::Record;
    case K::Midi: return Kind::Midi;
    case K::Message: case K::HideMessage: case K::StageMessage: break;
    }
    return Kind::Retired;
}
QString title(Kind k)
{
    switch (k) {
    case Kind::Slide: return QStringLiteral("Show a slide");
    case Kind::NextSlide: return QStringLiteral("Next slide");
    case Kind::PreviousSlide: return QStringLiteral("Previous slide");
    case Kind::Media: return QStringLiteral("Play media");
    case Kind::Audio: return QStringLiteral("Play audio");
    case Kind::Playlist: return QStringLiteral("DJ playlist");
    case Kind::VideoInput: return QStringLiteral("Show video input");
    case Kind::Prop: return QStringLiteral("Prop");
    case Kind::Timer: return QStringLiteral("Run timer");
    case Kind::ShowTimer: return QStringLiteral("Show timer");
    case Kind::AdjustTimer: return QStringLiteral("Change timer by");
    case Kind::Look: return QStringLiteral("Look");
    case Kind::StageLayout: return QStringLiteral("Stage layout");
    case Kind::Clear: return QStringLiteral("Clear layer");
    case Kind::ClearGroup: return QStringLiteral("Clear group");
    case Kind::ClearAll: return QStringLiteral("Clear everything");
    case Kind::Macro: return QStringLiteral("Run macro");
    case Kind::Timeline: return QStringLiteral("Timeline");
    case Kind::Record: return QStringLiteral("Recording");
    case Kind::Midi: return QStringLiteral("Send MIDI");
    case Kind::Retired: break;
    }
    return QStringLiteral("No longer available");
}
QString symbol(Kind k)
{
    switch (k) {
    case Kind::Slide: return QStringLiteral("rectangle.on.rectangle");
    case Kind::NextSlide: return QStringLiteral("forward.end");
    case Kind::PreviousSlide: return QStringLiteral("backward.end");
    case Kind::Media: return QStringLiteral("photo.on.rectangle");
    case Kind::Audio: return QStringLiteral("speaker.wave.2");
    case Kind::Playlist: return QStringLiteral("headphones");
    case Kind::VideoInput: return QStringLiteral("video");
    case Kind::Prop: return QStringLiteral("seal");
    case Kind::Timer: return QStringLiteral("timer");
    case Kind::ShowTimer: return QStringLiteral("display");
    case Kind::AdjustTimer: return QStringLiteral("goforward");
    case Kind::Look: return QStringLiteral("square.grid.3x3");
    case Kind::StageLayout: return QStringLiteral("person.and.background.dotted");
    case Kind::Clear: case Kind::ClearGroup: case Kind::ClearAll: return QStringLiteral("xmark.circle");
    case Kind::Macro: return QStringLiteral("bolt");
    case Kind::Timeline: return QStringLiteral("point.topleft.down.to.point.bottomright.curvepath");
    case Kind::Record: return QStringLiteral("record.circle");
    case Kind::Midi: return QStringLiteral("pianokeys");
    case Kind::Retired: break;
    }
    return QStringLiteral("circle.slash");
}
QList<MediaItem> inputs(const Workspace &ws) { QList<MediaItem> r; for (const auto &p : ws.media.items()) for (const auto &m : p.items) if (m.kind == MediaItem::Kind::Input) r.append(m); return r; }
QList<MediaPlaylist> djPlaylists(const Workspace &ws) { QList<MediaPlaylist> r; for (const auto &p : ws.media.items()) if (p.dj) r.append(p); return r; }

std::optional<Command> make(Kind k, AppContext &c)
{
    const auto &ws = *c.workspace();
    auto *open = c.documents()->current();
    auto firstMedia = [&](bool audio) { for (const auto &p : ws.media.items()) if (p.isAudio == audio && !p.items.isEmpty()) return p.items.first(); return MediaItem({}, {}, audio ? MediaItem::Kind::Audio : MediaItem::Kind::Image); };
    switch (k) {
    case Kind::Slide: {
        if (!open) return Command::slide({}, {});
        const auto chosen = c.documents()->selectedCues();
        const auto &seq = open->sequence();
        return Command::slide(open->path(), chosen.size() == 1 ? *chosen.begin() : seq.isEmpty() ? QString() : seq.first().cue.id());
    }
    case Kind::NextSlide: return Command::nextSlide();
    case Kind::PreviousSlide: return Command::previousSlide();
    case Kind::Media: return Command::media(firstMedia(false));
    case Kind::Audio: return Command::audio(firstMedia(true));
    case Kind::Playlist: if (const auto l = djPlaylists(ws); !l.isEmpty()) return Command::playlist(l.first().id, Command::PlaylistCommand::Play); break;
    case Kind::VideoInput: if (const auto l = inputs(ws); !l.isEmpty()) return Command::videoInput(l.first().id); break;
    case Kind::Prop: if (!ws.props.items().isEmpty()) return Command::prop(ws.props.items().first().id, true); break;
    case Kind::Timer: if (!ws.timers.items().isEmpty()) return Command::timer(ws.timers.items().first().id, Command::TimerCommand::Start); break;
    case Kind::ShowTimer: if (!ws.timers.items().isEmpty()) return Command::showTimer(ws.timers.items().first().id, true); break;
    case Kind::AdjustTimer: if (!ws.timers.items().isEmpty()) return Command::adjustTimer(ws.timers.items().first().id, 60); break;
    case Kind::Look: if (!ws.looks.items().isEmpty()) return Command::look(ws.looks.items().first().id); break;
    case Kind::StageLayout: for (const auto &s : ws.screens.items()) if (s.isStage && !ws.stageLayouts.items().isEmpty()) return Command::stageLayout(s.id, ws.stageLayouts.items().first().id); break;
    case Kind::Clear: return Command::clear(OutputLayer::Slide);
    case Kind::ClearGroup: if (!ws.clearGroups.items().isEmpty()) return Command::clearGroup(ws.clearGroups.items().first().id); break;
    case Kind::ClearAll: return Command::clearAll();
    case Kind::Macro: if (!ws.macros.items().isEmpty()) return Command::macro(ws.macros.items().first().id, ws.macros.items().first().name); break;
    case Kind::Timeline: return Command::timeline(open ? open->path() : QString(), true);
    case Kind::Record: return Command::record(true);
    case Kind::Midi: return Command::midi({0x90, 60, 100});
    case Kind::Retired: break;
    }
    return std::nullopt;
}
QString missing(Kind k)
{
    switch (k) {
    case Kind::Prop: return QStringLiteral("Add a prop first");
    case Kind::Timer: case Kind::ShowTimer: case Kind::AdjustTimer: return QStringLiteral("Add a timer first");
    case Kind::VideoInput: return QStringLiteral("Add a video input to the media bin first");
    case Kind::Playlist: return QStringLiteral("Add a playlist in the DJ panel first");
    case Kind::StageLayout: return QStringLiteral("Add a stage screen and a stage layout first");
    case Kind::ClearGroup: return QStringLiteral("Add a clear group first");
    case Kind::Look: return QStringLiteral("Add a look first");
    default: return QStringLiteral("Nothing to choose from yet");
    }
}

bool failureMatters(const Command &c) { return c.kind != K::NextSlide && c.kind != K::PreviousSlide && c.kind != K::Macro; }
QString failure(const Command &c)
{
    switch (c.kind) {
    case K::Slide: return QStringLiteral("the slide is gone or switched off.");
    case K::Timeline: return QStringLiteral("this presentation has no timeline.");
    case K::Record: return QStringLiteral("recording did not respond.");
    case K::Midi: return QStringLiteral("no MIDI output took it.");
    default: return QStringLiteral("it could not be carried out.");
    }
}
template<class T, class ID> static bool has(const QList<T> &l, const ID &id) { for (const auto &x : l) if (x.id == id) return true; return false; }
template<class T, class ID> static QString named(const QList<T> &l, const ID &id) { for (const auto &x : l) if (x.id == id) return u'“' + x.name + u'”'; return QStringLiteral("that was deleted"); }

QString problem(const Command &c, AppContext &context)
{
    const auto &ws = *context.workspace();
    auto gone = [](bool there, const char *words) { return there ? QString() : QString::fromLatin1(words); };
    auto presentation = [&](const QString &p) { return p.isEmpty() ? QStringLiteral("no presentation is chosen.") : gone(QFileInfo::exists(ws.locate(p)), "the presentation file is missing."); };
    switch (c.kind) {
    case K::Clear: case K::ClearAll: case K::NextSlide: case K::PreviousSlide: case K::Record: return {};
    case K::Message: case K::HideMessage: case K::StageMessage: return QStringLiteral("messages are not part of Amvon any more.");
    case K::Playlist: return gone(has(djPlaylists(ws), c.id), "the playlist was deleted.");
    case K::VideoInput: { const auto l = inputs(ws); return gone(l.isEmpty() || has(l, c.id), "the video input was deleted."); }
    case K::ClearGroup: return gone(ws.clearGroups.find(c.id), "the clear group was deleted.");
    case K::Look: return gone(ws.looks.find(c.id), "the look was deleted.");
    case K::StageLayout: return !ws.screens.find(c.id) ? QStringLiteral("the stage screen was deleted.") : gone(ws.stageLayouts.find(c.layout), "the stage layout was deleted.");
    case K::Macro: return gone(macros::find(c.text, c.name, ws.macros.items()), "the macro is missing.");
    case K::Timer: case K::ShowTimer: case K::AdjustTimer: return gone(ws.timers.find(c.id), "the timer was deleted.");
    case K::Prop: return gone(ws.props.find(c.id), "the prop was deleted.");
    case K::Media: case K::Audio:
        if (!c.item || c.item->path.isEmpty()) return QStringLiteral("no file is chosen.");
        return gone(c.item->kind == MediaItem::Kind::Input || context.resolve(QUrl::fromLocalFile(c.item->path)), "the file is missing.");
    case K::Slide: { const auto p = presentation(c.text); return !p.isEmpty() ? p : gone(!c.name.isEmpty(), "no slide is chosen."); }
    case K::Timeline: return presentation(c.text);
    case K::Midi: return gone(!c.bytes.isEmpty(), "the MIDI message is empty.");
    }
    return {};
}
QString summary(const Command &c, AppContext &context)
{
    const auto &ws = *context.workspace();
    auto file = [](const QString &p) { return p.isEmpty() ? QStringLiteral("not chosen") : u'“' + QFileInfo(p).completeBaseName() + u'”'; };
    auto media = [&] { return !c.item ? QStringLiteral("not chosen") : c.item->name.isEmpty() ? file(c.item->path) : u'“' + c.item->name + u'”'; };
    switch (c.kind) {
    case K::Clear: return QStringLiteral("Clear ") + amvon::title(c.layer).toLower();
    case K::ClearAll: return QStringLiteral("Clear everything");
    case K::ClearGroup: return QStringLiteral("Clear group ") + named(ws.clearGroups.items(), c.id);
    case K::Look: return QStringLiteral("Look ") + named(ws.looks.items(), c.id);
    case K::StageLayout: return QStringLiteral("Stage layout %1 on %2").arg(named(ws.stageLayouts.items(), c.layout), named(ws.screens.items(), c.id));
    case K::Macro: { const auto *m = macros::find(c.text, c.name, ws.macros.items()); const QString n = m ? m->name : c.name; return QStringLiteral("Run macro ") + (n.isEmpty() ? QStringLiteral("that was deleted") : u'“' + n + u'”'); }
    case K::Timer: return (c.timerCommand == Command::TimerCommand::Start ? QStringLiteral("Start") : c.timerCommand == Command::TimerCommand::Stop ? QStringLiteral("Stop") : QStringLiteral("Reset")) + QStringLiteral(" timer ") + named(ws.timers.items(), c.id);
    case K::ShowTimer: return (c.on ? QStringLiteral("Show timer ") : QStringLiteral("Hide timer ")) + named(ws.timers.items(), c.id);
    case K::AdjustTimer: return (c.by < 0 ? QStringLiteral("Take %1 from timer ").arg(lengths::text(-c.by)) : QStringLiteral("Add %1 to timer ").arg(lengths::text(c.by))) + named(ws.timers.items(), c.id);
    case K::Message: case K::HideMessage: case K::StageMessage: return QStringLiteral("A message");
    case K::Prop: return (c.on ? QStringLiteral("Show prop ") : QStringLiteral("Hide prop ")) + named(ws.props.items(), c.id);
    case K::Media: return QStringLiteral("Play media ") + media();
    case K::Audio: return QStringLiteral("Play audio ") + media();
    case K::Playlist: return (c.playlistCommand == Command::PlaylistCommand::Play ? QStringLiteral("Play playlist ") : QStringLiteral("Start or stop playlist ")) + named(djPlaylists(ws), c.id);
    case K::VideoInput: return QStringLiteral("Show video input ") + named(inputs(ws), c.id);
    case K::Slide: return QStringLiteral("Show a slide from ") + file(c.text);
    case K::NextSlide: return QStringLiteral("Next slide");
    case K::PreviousSlide: return QStringLiteral("Previous slide");
    case K::Timeline: return (c.on ? QStringLiteral("Play timeline of ") : QStringLiteral("Stop timeline of ")) + file(c.text);
    case K::Record: return c.on ? QStringLiteral("Start recording") : QStringLiteral("Stop recording");
    case K::Midi: { const auto m = MidiParts::from(c.bytes); return QStringLiteral("Send MIDI: ") + (m ? m->title() : MidiParts::hex(c.bytes)); }
    }
    return {};
}

} // namespace amvon::commands

namespace amvon {

std::optional<MidiParts> MidiParts::from(const QList<int> &b)
{
    if (b.isEmpty()) return std::nullopt;
    for (const auto k : kinds) {
        if ((b[0] & 0xF0) != int(k) || b.size() != (k == Kind::ProgramChange ? 2 : 3)) continue;
        for (qsizetype i = 1; i < b.size(); ++i) if (b[i] < 0 || b[i] > 127) return std::nullopt;
        return MidiParts{k, (b[0] & 0x0F) + 1, b[1], b.size() > 2 ? b[2] : 0};
    }
    return std::nullopt;
}
QList<int> MidiParts::bytes() const
{
    QList<int> r{int(kind) | (qBound(1, channel, 16) - 1), qBound(0, first, 127)};
    if (kind != Kind::ProgramChange) r.append(qBound(0, second, 127));
    return r;
}
QString MidiParts::title(Kind k) { return k == Kind::NoteOn ? QStringLiteral("Note on") : k == Kind::NoteOff ? QStringLiteral("Note off") : k == Kind::ControlChange ? QStringLiteral("Control change") : QStringLiteral("Program change"); }
QString MidiParts::firstName(Kind k) { return k == Kind::ControlChange ? QStringLiteral("Controller") : k == Kind::ProgramChange ? QStringLiteral("Program") : QStringLiteral("Note"); }
QString MidiParts::secondName(Kind k) { return k == Kind::ControlChange ? QStringLiteral("Value") : k == Kind::ProgramChange ? QString() : QStringLiteral("Velocity"); }
QString MidiParts::noteName(int n)
{
    static const QStringList names{"C", "C♯", "D", "D♯", "E", "F", "F♯", "G", "G♯", "A", "A♯", "B"};
    n = qBound(0, n, 127);
    return names[n % 12] + QString::number(n / 12 - 1);
}
QString MidiParts::title() const
{
    switch (kind) {
    case Kind::NoteOn: case Kind::NoteOff: return QStringLiteral("%1 %2 (%3), channel %4").arg(title(kind), QString::number(first), noteName(first), QString::number(channel));
    case Kind::ControlChange: return QStringLiteral("Controller %1 = %2, channel %3").arg(first).arg(second).arg(channel);
    case Kind::ProgramChange: return QStringLiteral("Program %1, channel %2").arg(first).arg(channel);
    }
    return {};
}
QString MidiParts::hex(const QList<int> &b) { QStringList l; for (const int x : b) l.append(QString::number(x & 0xFF, 16).toUpper().rightJustified(2, u'0')); return l.join(u' '); }
std::optional<QList<int>> MidiParts::fromHex(const QString &s)
{
    QList<int> r;
    for (const auto &p : QString(s).replace(u',', u' ').split(u' ', Qt::SkipEmptyParts)) { bool ok = false; const int n = p.toInt(&ok, 16); if (!ok || n < 0 || n > 255) return std::nullopt; r.append(n); }
    return r;
}

} // namespace amvon
