#include "Live.h"
#include <QFileInfo>
#include "Feature.h"

namespace amvon {

LiveState::LiveState(QObject *parent) : QObject(parent) { mediaTransition_ = {Transition::Kind::Dissolve, 1}; }
void LiveState::touch()
{
    if (const auto now = activeLayers(); now != layersBefore) { layersBefore = now; emit activeLayersChanged(); }
    if (waiting) return;
    waiting = true;
    QMetaObject::invokeMethod(this, [this] { waiting = false; emit settled(); }, Qt::QueuedConnection);
}
bool LiveState::isActive(OutputLayer l) const
{
    switch (l) {
    case OutputLayer::Mask: return false;
    case OutputLayer::Timers: return shownTimer_.has_value();
    case OutputLayer::Props: return !props_.isEmpty();
    case OutputLayer::Announcements: return announcement_ || announcementMedia_;
    case OutputLayer::Slide: return slide_.has_value();
    case OutputLayer::Media: return media_.has_value();
    case OutputLayer::VideoInput: return videoInput_.has_value();
    case OutputLayer::Audio: return audio_.has_value();
    }
    return false;
}
void LiveState::clear(OutputLayer l)
{
    switch (l) {
    case OutputLayer::Mask: break;
    case OutputLayer::Timers: setShownTimer({}); break;
    case OutputLayer::Props: setProps({}); break;
    case OutputLayer::Announcements: setAnnouncement({}); setAnnouncementMedia({}); break;
    case OutputLayer::Slide: setSlide({}); break;
    case OutputLayer::Media: setMedia({}); break;
    case OutputLayer::VideoInput: setVideoInput({}); break;
    case OutputLayer::Audio: setAudio({}); break;
    }
}
QStringList LiveState::activeLayers() const { QStringList r; for (auto l : allLayers) if (isActive(l)) r.append(json::name(l)); return r; }
QString LiveState::slideTitle() const
{
    if (!slide_) return {};
    if (!slide_->document.isEmpty()) return QFileInfo(slide_->document).completeBaseName();
    return slide_->groupName.isEmpty() ? QStringLiteral("Slide") : slide_->groupName;
}
QString LiveState::slidePlace() const
{
    QStringList r;
    if (slide_ && !slide_->document.isEmpty() && !slide_->groupName.isEmpty()) r << slide_->groupName;
    if (slide_ && slide_->total > 1) r << QStringLiteral("%1 of %2").arg(slide_->index + 1).arg(slide_->total);
    return r.join(QStringLiteral(", "));
}

CommandCenter::CommandCenter(AppContext *c) : QObject(c), context(c) {}
bool CommandCenter::perform(const QJsonObject &command)
{
    const auto c = Command::from(command);
    if (!c) { qWarning() << "Amvon: not a command:" << command; return false; }
    return run(*c);
}
bool CommandCenter::run(const Command &c)
{
    if (depth >= 16) return false; // macros may call macros
    struct Deeper { int &d; explicit Deeper(int &d) : d(d) { ++d; } ~Deeper() { --d; } } deeper(depth);
    emit performed(c);
    // A handler may add another one while it runs.
    for (qsizetype i = 0; i < handlers.size(); ++i) if (const auto h = handlers[i]; h(c)) return true;
    auto &live = *context->live();
    auto &ws = *context->workspace();
    using K = Command::Kind;
    switch (c.kind) {
    case K::Clear: live.clear(c.layer); break;
    case K::ClearAll: for (auto l : allLayers) live.clear(l); break;
    case K::ClearGroup: if (const auto *g = ws.clearGroups.find(c.id)) for (auto l : g->layers.list()) live.clear(l); break;
    case K::Look: live.setLook(c.id); break;
    case K::Macro: {
        const MacroSpec *m = nullptr;
        for (const auto &x : ws.macros.items()) if (sameID(x.id, c.text)) { m = &x; break; }
        if (!m) for (const auto &x : ws.macros.items()) if (x.name == c.name) { m = &x; break; }
        if (!m) return false;
        const auto list = m->commands; // the list may change while its commands run
        for (const auto &x : list) run(x);
        break;
    }
    case K::Prop: { auto p = live.props(); p.removeAll(c.id); if (c.on) p.append(c.id); live.setProps(p); break; }
    case K::Media: if (announcing) live.setAnnouncementMedia(LiveMedia{*c.item}); else live.setMedia(LiveMedia{*c.item}); break;
    case K::Audio: live.setAudio(LiveMedia{*c.item}); break;
    case K::VideoInput: live.setVideoInput(c.id); break;
    case K::StageLayout: return ws.screens.editItem(c.id, [&](ScreenSpec &s) { s.stageLayout = c.layout; });
    case K::Slide: { auto *d = context->documents()->document(ws.locate(c.text)); return d && show(c.name, d); }
    case K::NextSlide: return step(1);
    case K::PreviousSlide: return step(-1);
    case K::Timer: case K::ShowTimer: case K::AdjustTimer: case K::Timeline: case K::Record: case K::Midi: case K::Playlist: case K::Message: case K::HideMessage: case K::StageMessage: return false;
    }
    return true;
}
bool CommandCenter::show(const QString &id, PresentationDocument *doc, std::optional<int> position, std::optional<bool> asAnnouncement)
{
    if (!doc) return false;
    const bool announces = asAnnouncement.value_or(doc->content().isAnnouncement());
    const auto seq = doc->sequence();
    qsizetype i = -1;
    if (position && *position >= 0 && *position < seq.size() && sameID(seq[*position].cue.id(), id)) i = *position;
    for (qsizetype k = 0; i < 0 && k < seq.size(); ++k) if (sameID(seq[k].cue.id(), id)) i = k;
    if (i < 0 || !seq[i].cue.isEnabled()) return false;
    const ProCue cue = seq[i].cue;
    // Macros first, so a slide's own action of the same kind wins. Clears next, so they do not undo what the slide starts.
    QList<ProAction> list;
    for (const auto &a : cue.actions()) if (a.isEnabled()) list.append(a);
    for (const auto &a : std::as_const(list)) if (a.is(ProAction::Timer)) actions::addMissingTimer(a, *context->workspace());
    auto rank = [](const ProAction &a) { return a.is(ProAction::Macro) ? 0 : a.is(ProAction::Clear) || a.is(ProAction::ClearGroup) ? 1 : 2; };
    for (int r = 0; r <= 2; ++r)
        for (const auto &a : std::as_const(list))
            if (rank(a) == r)
                for (const auto &c : actions::commands(a, *context)) {
                    if (announces && c.kind == Command::Kind::Media) announce([&] { return run(c); });
                    else run(c);
                }
    if (auto slide = cue.slide()) {
        // A slide without its own transition uses the presentation's.
        if (!actions::setsTransition(slide->raw.message(5)))
            if (const auto t = doc->content().raw.message(18); actions::setsTransition(t)) slide->raw.setMessage(5, t);
        LiveSlide l;
        l.document = doc->path(); l.cueID = cue.id(); l.slide = *slide; l.groupName = seq[i].group.name(); l.index = int(i); l.total = int(seq.size());
        for (qsizetype k = i + 1; k < seq.size(); ++k)
            if (seq[k].cue.isEnabled()) { l.next = seq[k].cue.slide(); l.nextFits = doc->content().isScripture(seq[k].cue); break; }
        l.fits = doc->content().isScripture(cue);
        if (announces) context->live()->setAnnouncement(l); else context->live()->setSlide(l);
    }
    emit context->didShow(doc, cue.id());
    return true;
}
bool CommandCenter::step(int d)
{
    if (const auto &on = context->live()->slide(); on && !on->document.isEmpty())
        if (auto *doc = context->documents()->document(on->document)) return step(d, doc, false);
    auto *doc = context->documents()->current();
    return doc && step(d, doc, doc->isAnnouncement());
}
bool CommandCenter::step(int d, PresentationDocument *doc, bool asAnnouncement)
{
    const auto seq = doc->sequence();
    const auto &on = asAnnouncement ? context->live()->announcement() : context->live()->slide();
    qsizetype i = on && files::same(on->document, doc->path()) ? on->index + d : d > 0 ? 0 : seq.size() - 1;
    while (i >= 0 && i < seq.size() && !seq[i].cue.isEnabled()) i += d;
    // Only the main slides lead on through a playlist by themselves.
    if (i < 0 || i >= seq.size()) { if (!asAnnouncement) emit context->reachedEnd(d); return false; }
    return show(seq[i].cue.id(), doc, int(i), asAnnouncement);
}

} // namespace amvon
