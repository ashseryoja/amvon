#include "CommandText.h"
#include "Automation/Midi/MidiMessage.h"
#include <QFileInfo>

namespace amvon {

using K = Command::Kind;

QString CommandText::layer(OutputLayer l)
{
    switch (l) {
    case OutputLayer::Mask: return QStringLiteral("mask");
    case OutputLayer::Timers: return QStringLiteral("timers");
    case OutputLayer::Props: return QStringLiteral("props");
    case OutputLayer::Announcements: return QStringLiteral("announcements");
    case OutputLayer::Slide: return QStringLiteral("slide");
    case OutputLayer::Media: return QStringLiteral("media");
    case OutputLayer::VideoInput: return QStringLiteral("video input");
    case OutputLayer::Audio: break;
    }
    return QStringLiteral("audio");
}
QString CommandText::title(const Command &c) const
{
    const auto &ws = *context->workspace();
    const auto quoted = [](const QString &s) { return u'“' + s + u'”'; };
    const auto gone = QStringLiteral("that no longer exists");
    const auto name = [&](const auto &store, const QUuid &id) { const auto *x = store.find(id); return x ? quoted(x->name) : gone; };
    const auto file = [&](const QString &path) { return quoted(QFileInfo(path).completeBaseName()); };
    switch (c.kind) {
    case K::Clear: return QStringLiteral("Clear ") + layer(c.layer);
    case K::ClearAll: return QStringLiteral("Clear everything");
    case K::ClearGroup: return QStringLiteral("Clear group ") + name(ws.clearGroups, c.id);
    case K::Look: return QStringLiteral("Switch to look ") + name(ws.looks, c.id);
    case K::StageLayout: { const auto *s = ws.screens.find(c.id); return QStringLiteral("Show stage layout ") + name(ws.stageLayouts, c.layout) + QStringLiteral(" on ") + (s ? s->name : QStringLiteral("a missing screen")); }
    case K::Macro: {
        const auto *m = ProReference{c.text, c.name}.find(ws.macros.items());
        return QStringLiteral("Run macro ") + (m ? quoted(m->name) : c.name.isEmpty() ? gone : quoted(c.name));
    }
    case K::Timer: return (c.timerCommand == Command::TimerCommand::Start ? QStringLiteral("Start") : c.timerCommand == Command::TimerCommand::Stop ? QStringLiteral("Stop") : QStringLiteral("Reset")) + QStringLiteral(" timer ") + name(ws.timers, c.id);
    case K::ShowTimer: return (c.on ? QStringLiteral("Show timer ") : QStringLiteral("Hide timer ")) + name(ws.timers, c.id);
    case K::AdjustTimer: return (c.by < 0 ? QStringLiteral("Take %1 s from timer ").arg(qint64(-c.by)) : QStringLiteral("Add %1 s to timer ").arg(qint64(c.by))) + name(ws.timers, c.id);
    case K::Message: case K::HideMessage: case K::StageMessage: return QStringLiteral("A message (no longer available)");
    case K::Prop: return (c.on ? QStringLiteral("Show prop ") : QStringLiteral("Hide prop ")) + name(ws.props, c.id);
    case K::Media: return QStringLiteral("Play media ") + quoted(c.item ? c.item->name : QString());
    case K::Audio: return QStringLiteral("Play audio ") + quoted(c.item ? c.item->name : QString());
    case K::Playlist: return (c.playlistCommand == Command::PlaylistCommand::Play ? QStringLiteral("Play playlist ") : QStringLiteral("Start or stop playlist ")) + name(ws.media, c.id);
    case K::VideoInput: { for (const auto &i : inputs()) if (i.id == c.id) return QStringLiteral("Show video input ") + quoted(i.name); return QStringLiteral("Show video input ") + gone; }
    case K::Slide: {
        const auto *d = document(c.text);
        if (!d) return QStringLiteral("Show a slide from ") + file(c.text);
        const auto &seq = d->sequence();
        for (qsizetype i = 0; i < seq.size(); ++i) if (sameID(seq[i].cue.id(), c.name)) return QStringLiteral("Show %1, slide %2").arg(file(c.text)).arg(i + 1);
        return QStringLiteral("Show a deleted slide from ") + file(c.text);
    }
    case K::NextSlide: return QStringLiteral("Next slide");
    case K::PreviousSlide: return QStringLiteral("Previous slide");
    case K::Timeline: return (c.on ? QStringLiteral("Play timeline of ") : QStringLiteral("Pause timeline of ")) + file(c.text);
    case K::Record: return c.on ? QStringLiteral("Start recording") : QStringLiteral("Stop recording");
    case K::Midi: { const auto m = MidiMessage::from(MidiMessage::bytesOf(c.bytes)); return QStringLiteral("Send MIDI: ") + (m ? m->title() : QStringLiteral("empty message")); }
    }
    return {};
}
QString CommandText::symbol(const Command &c)
{
    switch (c.kind) {
    case K::Clear: case K::ClearAll: case K::ClearGroup: return QStringLiteral("xmark.circle");
    case K::Look: return QStringLiteral("square.on.square");
    case K::StageLayout: return QStringLiteral("person.wave.2");
    case K::Macro: return QStringLiteral("square.stack.3d.up");
    case K::Timer: case K::ShowTimer: case K::AdjustTimer: return QStringLiteral("timer");
    case K::Message: case K::HideMessage: case K::StageMessage: return QStringLiteral("circle.slash");
    case K::Prop: return QStringLiteral("seal");
    case K::Media: return QStringLiteral("photo.on.rectangle");
    case K::Audio: return QStringLiteral("speaker.wave.2");
    case K::Playlist: return QStringLiteral("headphones");
    case K::VideoInput: return QStringLiteral("video");
    case K::Slide: return QStringLiteral("rectangle.on.rectangle");
    case K::NextSlide: return QStringLiteral("forward.end");
    case K::PreviousSlide: return QStringLiteral("backward.end");
    case K::Timeline: return QStringLiteral("point.topleft.down.to.point.bottomright.curvepath");
    case K::Record: return QStringLiteral("record.circle");
    case K::Midi: break;
    }
    return QStringLiteral("pianokeys");
}
QList<MediaItem> CommandText::inputs() const
{
    QList<MediaItem> r;
    for (const auto &p : context->workspace()->media.items()) for (const auto &m : p.items) if (m.kind == MediaItem::Kind::Input) r.append(m);
    return r;
}
PresentationDocument *CommandText::document(const QString &path) const
{
    const auto file = context->workspace()->locate(path);
    return QFileInfo::exists(file) ? context->documents()->document(file) : nullptr;
}
QList<CommandText::Section> CommandText::sections() const
{
    const auto &ws = *context->workspace();
    QList<Section> all;
    const auto add = [&](const char *title, const QList<Command> &l) { if (!l.isEmpty()) all.append({QString::fromLatin1(title), l}); };
    QList<Command> l{Command::nextSlide(), Command::previousSlide()};
    add("Slides", l);
    l = {Command::clearAll()};
    for (const auto x : allLayers) if (x != OutputLayer::Mask) l.append(Command::clear(x));
    add("Clear", l);
    l.clear();
    for (const auto &m : ws.macros.items()) l.append(Command::macro(m.id, m.name));
    add("Macros", l);
    l.clear();
    for (const auto &x : ws.looks.items()) l.append(Command::look(x.id));
    add("Looks", l);
    l.clear();
    for (const auto &t : ws.timers.items()) l += {Command::timer(t.id, Command::TimerCommand::Start), Command::timer(t.id, Command::TimerCommand::Stop), Command::timer(t.id, Command::TimerCommand::Reset), Command::showTimer(t.id, true), Command::showTimer(t.id, false)};
    add("Timers", l);
    l.clear();
    for (const auto &p : ws.props.items()) l += {Command::prop(p.id, true), Command::prop(p.id, false)};
    add("Props", l);
    l.clear();
    for (const auto &p : ws.media.items()) if (!p.isAudio) for (const auto &m : p.items) if (m.kind != MediaItem::Kind::Input) l.append(Command::media(m));
    add("Media", l);
    l.clear();
    for (const auto &i : inputs()) l.append(Command::videoInput(i.id));
    add("Video inputs", l);
    l.clear();
    for (const auto &p : ws.media.items()) if (p.isAudio) for (const auto &m : p.items) l.append(Command::audio(m));
    add("Audio", l);
    l.clear();
    for (const auto &p : ws.media.items()) if (p.dj) l += {Command::playlist(p.id, Command::PlaylistCommand::Press), Command::playlist(p.id, Command::PlaylistCommand::Play)};
    add("DJ", l);
    l.clear();
    for (const auto &s : ws.screens.items()) if (s.isStage) for (const auto &x : ws.stageLayouts.items()) l.append(Command::stageLayout(s.id, x.id));
    add("Stage layouts", l);
    add("Recording", {Command::record(true), Command::record(false)});
    return all;
}

} // namespace amvon
