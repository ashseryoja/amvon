#include "AutoAdvance.h"
#include <cmath>

namespace amvon {

AutoAdvance::AutoAdvance(AppContext *c, QObject *parent) : QObject(parent), context(c)
{
    for (int i = 0; i < 2; ++i) {
        sides[i].timer.setSingleShot(true);
        sides[i].timer.setTimerType(Qt::PreciseTimer);
        connect(&sides[i].timer, &QTimer::timeout, this, [this, i] { fire(i); });
    }
    clock.setSingleShot(true);
    connect(&clock, &QTimer::timeout, this, &AutoAdvance::count);
    // A slide that is only redrawn after an edit keeps its cue and place, and so its time.
    connect(c, &AppContext::didShow, this, [this] {
        auto *l = context->live();
        if (const auto &s = l->slide(); s && s->stamp != sides[0].seen) start(s, false);
        if (const auto &a = l->announcement(); a && a->stamp != sides[1].seen) start(a, true);
    });
    connect(c->live(), &LiveState::slideChanged, this, [this] { if (!context->live()->slide()) cancel(false); });
    connect(c->live(), &LiveState::announcementChanged, this, [this] { if (!context->live()->announcement()) cancel(true); });
}
void AutoAdvance::setPaused(bool v)
{
    if (v == paused) return;
    paused = v;
    if (v) { cancel(false); cancel(true); } else { start(context->live()->slide(), false); start(context->live()->announcement(), true); }
    emit changed();
}
int AutoAdvance::left() const { const auto &s = sides[sides[0].run ? 0 : 1]; return s.run ? int(std::ceil(qMax(0, s.timer.remainingTime()) / 1000.0)) : 0; }
void AutoAdvance::count()
{
    if (!isRunning()) return;
    emit leftChanged();
    // Awake once a second, right when the number changes.
    const auto &s = sides[sides[0].run ? 0 : 1];
    const int rest = qMax(0, s.timer.remainingTime()) % 1000;
    clock.start(rest < 5 ? 1000 : rest + 5);
}
void AutoAdvance::cancel(bool side) { sides[side].timer.stop(); if (!sides[side].run) return; sides[side].run.reset(); emit changed(); }
void AutoAdvance::start(const std::optional<LiveSlide> &s, bool side)
{
    cancel(side);
    if (!s) return;
    sides[side].seen = s->stamp;
    if (paused || s->document.isEmpty()) return;
    const auto *d = context->documents()->opened(s->document);
    const auto *cue = d ? d->content().cue(s->cueID) : nullptr;
    const auto a = cue ? cue->advance() : std::nullopt;
    if (!a) return;
    const double wait = qMax(a->seconds, 0.1);
    sides[side].run = Run{s->stamp, wait, a->target};
    sides[side].timer.start(int(std::lround(wait * 1000)));
    emit changed();
    count();
}
void AutoAdvance::fire(bool side)
{
    const auto run = sides[side].run;
    const auto s = side ? context->live()->announcement() : context->live()->slide();
    auto *d = run && s && !s->document.isEmpty() ? context->documents()->opened(s->document) : nullptr;
    cancel(side);
    if (!d) return;
    const auto seq = d->sequence();
    auto next = [&](int from) { for (int i = from; i < seq.size(); ++i) if (seq[i].cue.isEnabled()) return i; return -1; };
    if (run->target == ProAdvance::Target::First) { if (const int i = next(0); i >= 0) context->commands()->show(seq[i].cue.id(), d, i, side); return; }
    if (!side) { context->commands()->run(Command::nextSlide()); return; }
    if (const int i = next(s->index + 1); i >= 0) context->commands()->show(seq[i].cue.id(), d, i, true);
}

} // namespace amvon
