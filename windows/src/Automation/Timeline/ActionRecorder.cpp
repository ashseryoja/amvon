#include "ActionRecorder.h"

namespace amvon {

using K = Command::Kind;

ActionRecorder::ActionRecorder(AppContext *c, QObject *parent) : QObject(parent), context(c)
{
    connect(c->commands(), &CommandCenter::performed, this, [this](const Command &x) { if (!isMuted) add({x, {}, {}, {}}); });
    connect(c, &AppContext::didShow, this, [this](PresentationDocument *d, const QString &id) {
        if (isMuted || !d) return;
        const auto *cue = d->content().cue(id);
        if (!cue) return;
        Event e{{}, d->path(), *cue, {}};
        for (const auto &on : {context->live()->slide(), context->live()->announcement()}) if (!e.position && on && files::same(on->document, d->path()) && on->cueID == id) e.position = on->index;
        add(e);
    });
}
void ActionRecorder::add(const Event &e)
{
    // Everything one action causes happens before the event loop gets to the next call.
    if (events.isEmpty()) QMetaObject::invokeMethod(this, &ActionRecorder::flush, Qt::QueuedConnection);
    events.append(e);
}
void ActionRecorder::flush()
{
    const auto all = std::exchange(events, {});
    if (all.isEmpty() || !recorded) return;
    const auto found = actions(all,
        [this](const QString &id, const QString &name) {
            const auto &macros = context->workspace()->macros.items();
            for (const auto &m : macros) if (sameID(m.id, id)) return m.commands;
            for (const auto &m : macros) if (m.name == name) return m.commands;
            return QList<Command>();
        },
        [this](const ProCue &cue) { QList<Command> l; for (const auto &a : cue.actions()) if (a.isEnabled()) l += amvon::actions::commands(a, *context); return l; });
    for (const auto &a : found) recorded(a);
}

namespace {
/// The same command, even when it was put together twice: media get a new identifier each time a slide is read.
bool same(const Command &a, const Command &b)
{
    if (a.kind != b.kind) return false;
    if (a.kind == K::Media || a.kind == K::Audio) return files::same(a.item->path, b.item->path);
    if (a.kind == K::Macro) return sameID(a.text, b.text) || (!a.name.isEmpty() && a.name == b.name);
    return a == b;
}
bool isSlide(const Command &c) { return c.kind == K::Slide || c.kind == K::NextSlide || c.kind == K::PreviousSlide; }
}

QList<ActionRecorder::Action> ActionRecorder::actions(const QList<Event> &e, const std::function<QList<Command>(const QString &, const QString &)> &macro, const std::function<QList<Command>(const ProCue &)> &own)
{
    std::function<qsizetype(qsizetype)> after;
    /// Index after the commands a slide ran by itself, if they lead straight to the slide.
    const auto afterSlide = [&](qsizetype i) -> std::optional<qsizetype> {
        for (auto j = i; j < e.size(); ++j) {
            if (e[j].ran) continue;
            // The order in which a slide runs its own actions is not this module's business, so each is ticked off once.
            auto k = i;
            auto left = own(*e[j].cue);
            while (k < j && e[k].ran) {
                const auto n = std::find_if(left.begin(), left.end(), [&](const Command &c) { return same(c, *e[k].ran); });
                if (n == left.end()) break;
                left.erase(n);
                k = after(k);
            }
            return k == j ? std::optional(j + 1) : std::nullopt;
        }
        return std::nullopt;
    };
    /// Index after a command and everything it caused.
    after = [&](qsizetype i) -> qsizetype {
        if (i >= e.size() || !e[i].ran) return i + 1;
        const auto &c = *e[i].ran;
        if (c.kind == K::Macro) {
            auto k = i + 1;
            for (const auto &child : macro(c.text, c.name)) if (k < e.size() && e[k].ran && same(*e[k].ran, child)) k = after(k);
            return k;
        }
        return isSlide(c) ? afterSlide(i + 1).value_or(i + 1) : i + 1;
    };
    const auto slide = [&](qsizetype j) -> std::optional<Action> { if (e[j].ran) return std::nullopt; return Action{Command::slide(e[j].document, e[j].cue->id()), e[j].position}; };
    QList<Action> out;
    for (qsizetype i = 0; i < e.size();) {
        if (const auto j = afterSlide(i)) { if (const auto a = slide(*j - 1)) out.append(*a); i = *j; continue; }
        if (!e[i].ran) { ++i; continue; }
        const auto j = after(i);
        // The slide itself, so the cue means the same later.
        if (!isSlide(*e[i].ran)) out.append(Action{*e[i].ran, {}});
        else if (j > i + 1) { if (const auto a = slide(j - 1)) out.append(*a); }
        i = j;
    }
    return out;
}

} // namespace amvon
