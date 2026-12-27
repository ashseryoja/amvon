#include "OutputLayers.h"
#include "Core/DayTime.h"
#include <QTimer>
#include <algorithm>
#include <cmath>

namespace amvon {

// MARK: Slide
SlideNode::SlideNode(AppContext *c) : context(c), canvas(new SlideItem(body())) {}
bool SlideNode::isStacked() const
{
    QList<QRectF> r;
    if (picture.background && !picture.isPainted) r.append(QRectF({0, 0}, picture.canvas));
    for (qsizetype i = 0; i < picture.parts.size(); ++i)
        if (states[i].live.isVisible) r.append(i == 0 && picture.isPainted ? QRectF({0, 0}, picture.canvas) : picture.parts[i].region);
    for (qsizetype i = 0; i < r.size(); ++i) for (qsizetype k = i + 1; k < r.size(); ++k) if (r[i].intersects(r[k])) return true;
    return false;
}
void SlideNode::resize(const QSizeF &size, double r) { ratio = r; setPictureSize(size); canvas->setSize(size); }
LiveContent SlideNode::content(const SlidePlan::Part &p, const ProSlide &s, const LiveValues &live)
{
    return p.elements.size() == 1 ? live.content(p.elements.first(), s) : LiveContent();
}
SlideNode::Work SlideNode::jobs(const SlidePlan::Part &part, const LiveContent &live, const SlidePlan &plan, double scale, AppContext *context, bool isGround)
{
    if (!live.isVisible) return {};
    PartJob job{part, plan.canvas, scale, live, {}, std::nullopt};
    const auto look = [&](const QList<ProElement> &l) { for (const auto &e : l) if (const auto m = e.fillMedia()) if (const auto u = m->url()) if (const auto f = context->resolve(*m)) job.files.insert(*u, *f); };
    look(part.elements);
    if (live.slide) look(live.slide->elements());
    if (part.kind != SlidePlan::Part::Kind::Ticker || part.elements.isEmpty()) {
        if (isGround) { job.ground = plan.background; job.part.region = QRectF({0, 0}, plan.canvas); }
        return {{job}, {}};
    }
    // Scrolling text: all of it on a strip of its own, cut into tiles that fit a texture.
    ProElement e = part.elements.first();
    const auto s = scroller(e);
    const auto f = e.frame();
    e.raw.remove(9);
    e.setRotation(0); e.setOpacity(1); e.setFillEnabled(false); e.setStrokeEnabled(false); e.setTextScaling(ProElement::Scaling::None); setMargins(e, {});
    if (isHorizontal(s)) e.setLineTransform(ProElement::LineTransform::SingleLine);
    QSizeF strip;
    if (isHorizontal(s)) {
        // Measured on a line that never ends.
        auto wide = e;
        wide.setFrame({0, 0, 1e6, f.height});
        double w = 0;
        const TextLayout t(wide, live.text ? &*live.text : nullptr);
        for (const auto &l : t.lines()) w = qMax(w, l.rect.width());
        strip = QSizeF(std::ceil(w + 8), f.height);
    } else {
        const TextLayout t(e, live.text ? &*live.text : nullptr);
        strip = QSizeF(f.width, std::ceil(t.height) + 4);
        e.setVerticalAlignment(ProElement::VerticalAlignment::Top);
    }
    strip = strip.expandedTo(QSizeF(1, 1));
    e.setFrame({0, 0, strip.width(), strip.height()});
    job.part.elements = {e};
    job.canvas = strip;
    job.live = LiveContent{live.text, std::nullopt, std::nullopt, true};
    const double tile = qMax(64.0, std::floor(4096 / qMax(scale, 0.01)));
    Work w{{}, strip};
    for (double x = 0; x < strip.width(); x += tile) for (double y = 0; y < strip.height(); y += tile) {
        job.part.region = QRectF(x, y, qMin(tile, strip.width() - x), qMin(tile, strip.height() - y));
        w.jobs.append(job);
    }
    return w;
}
void SlideNode::show(const ProSlide &slide, int step, const LiveValues &live, bool now, std::function<void()> ready)
{
    const int mine = ++generation;
    from = slide; drawing = true;
    struct New { SlidePlan plan; QList<State> states; QList<Work> work; double scale; };
    auto n = std::make_shared<New>();
    n->plan = SlidePlan(slide);
    n->scale = SlideItem::pixelScale(n->plan.canvas, size(), ratio);
    QList<PartJob> all;
    for (qsizetype i = 0; i < n->plan.parts.size(); ++i) {
        const auto &p = n->plan.parts[i];
        n->states.append({content(p, slide, live)});
        n->work.append(jobs(p, n->states.last().live, n->plan, n->scale, context, i == 0 && paintsGround(n->plan)));
        all += n->work.last().jobs;
    }
    renderqueue::run(all, now, this, [this, n, mine, step, ready = std::move(ready), live](const QList<Picture> &pictures) {
        if (generation != mine) return;
        drawing = false;
        const RenderStatistics::Main count;
        const bool fresh = !hasContent;
        plan_ = n->plan; states = n->states; hasContent = true;
        picture = SlidePicture();
        picture.canvas = plan_.canvas;
        if (plan_.background) picture.background = plan_.background->color();
        picture.isPainted = paintsGround(plan_);
        picture.parts.resize(plan_.parts.size());
        static quint64 run = 0;
        ++run;
        qsizetype at = 0;
        for (qsizetype i = 0; i < plan_.parts.size(); ++i) {
            picture.parts[i].region = plan_.parts[i].region;
            picture.parts[i].run = run;
            const auto count = n->work[i].jobs.size();
            place(i, pictures.mid(at, count), n->work[i].strip, n->scale);
            at += count;
        }
        this->at = step;
        for (qsizetype i = 0; i < plan_.parts.size(); ++i)
            if (const auto &id = plan_.parts[i].element; !id.isEmpty()) picture.parts[i].isBuilt = plan_.builds.isShown(id, fresh && step == 0 ? -1 : step);
        if (ready) ready();
        if (fresh && step == 0) runBuilds(0);
        canvas->setPicture(picture);
        // Sizes may have changed while drawing.
        if (std::abs(pixels() - n->scale) > 0.001) sharpen(live, false);
    });
}
void SlideNode::update(const LiveValues &live, bool now)
{
    if (!hasContent || !from) return;
    for (qsizetype i = 0; i < plan_.parts.size(); ++i) {
        if (plan_.parts[i].kind == SlidePlan::Part::Kind::Still && plan_.parts[i].element.isEmpty()) continue;
        if (auto c = content(plan_.parts[i], *from, live); c != states[i].live || (now && states[i].isDrawing)) draw(i, c, now);
    }
}
void SlideNode::sharpen(const LiveValues &live, bool now)
{
    if (!hasContent || !from) return;
    const double px = pixels();
    for (qsizetype i = 0; i < states.size(); ++i) if (states[i].live.isVisible && std::abs(states[i].scale - px) > 0.001) draw(i, content(plan_.parts[i], *from, live), now);
}
void SlideNode::draw(qsizetype i, const LiveContent &live, bool now)
{
    states[i].live = live;
    states[i].isDrawing = live.isVisible;
    if (!live.isVisible) { picture.parts[i].isShown = false; canvas->setPicture(picture); return; }
    const double px = pixels();
    const auto w = jobs(plan_.parts[i], live, plan_, px, context, i == 0 && picture.isPainted);
    renderqueue::run(w.jobs, now, this, [this, i, live, px, strip = w.strip, mine = generation](const QList<Picture> &p) {
        if (mine != generation || i >= states.size() || states[i].live != live) return; // a newer value is already on its way
        states[i].isDrawing = false;
        place(i, p, strip, px);
        canvas->setPicture(picture);
    });
}
void SlideNode::place(qsizetype i, const QList<Picture> &pictures, const QSizeF &strip, double scale)
{
    auto &p = picture.parts[i];
    p.isShown = states[i].live.isVisible;
    if (!p.isShown) return;
    states[i].scale = scale;
    p.pictures = pictures;
    if (plan_.parts[i].kind == SlidePlan::Part::Kind::Ticker) {
        const auto &e = plan_.parts[i].elements.first();
        p.scrolls = true; p.scroller = scroller(e); p.strip = strip; p.turn = e.rotation(); p.opacity = e.opacity();
    }
}
void SlideNode::runBuilds(int step)
{
    for (const auto &e : plan_.builds.events) {
        if (e.step != step) continue;
        for (qsizetype i = 0; i < plan_.parts.size(); ++i) {
            if (plan_.parts[i].element != e.element) continue;
            auto &p = picture.parts[i];
            const bool was = p.isBuilt;
            p.isBuilt = e.isIn;
            if (e.isIn) { p.out.reset(); if (!was) p.in = Motion::arriving(e.transition, e.begin); }
            else if (was) p.out = Motion::leaving(e.transition, e.begin);
        }
    }
}
void SlideNode::advance(int step)
{
    if (!hasContent || step == at) return;
    if (step > at) for (int s = at + 1; s <= step; ++s) runBuilds(s);
    else for (qsizetype i = 0; i < plan_.parts.size(); ++i) if (const auto &id = plan_.parts[i].element; !id.isEmpty()) { auto &p = picture.parts[i]; p.in.reset(); p.out.reset(); p.isBuilt = plan_.builds.isShown(id, step); }
    at = step;
    canvas->setPicture(picture);
}
void SlideNode::prepare(const ProSlide &slide, const QSizeF &size, double ratio, const LiveValues &live, AppContext *context)
{
    const SlidePlan plan(slide);
    const double px = SlideItem::pixelScale(plan.canvas, size, ratio);
    if (px <= 0) return;
    QList<PartJob> all;
    for (qsizetype i = 0; i < plan.parts.size(); ++i) if (plan.parts[i].kind == SlidePlan::Part::Kind::Still) all += jobs(plan.parts[i], content(plan.parts[i], slide, live), plan, px, context, i == 0 && paintsGround(plan)).jobs;
    for (const auto &j : all) renderqueue::later([j] { j.draw(); });
}

// MARK: Stack
void LayerStack::commit(const QList<Shown> &wanted, bool animated, const Timing &entering, const Timing &exiting)
{
    const auto old = all;
    const auto has = [](const QList<Shown> &l, const QString &id) { return std::any_of(l.begin(), l.end(), [&](const Shown &s) { return s.id == id; }); };
    QList<Shown> away, fresh;
    for (const auto &o : old) if (!has(wanted, o.id)) away.append(o);
    for (const auto &w : wanted) if (!has(old, w.id)) fresh.append(w);
    all = wanted;
    // One picture replacing another dissolves exactly: whichever of the two is solid stays solid underneath the change.
    const bool swaps = away.size() == 1 && fresh.size() == 1;
    const auto covers = [](Transition::Kind k) { return k == Transition::Kind::Dissolve || k == Transition::Kind::Wipe; };
    const bool below = swaps && away[0].item->isOpaque() && !fresh[0].item->isOpaque() && covers(entering(fresh[0].id).kind) && animated;
    for (qsizetype i = 0; i < wanted.size(); ++i) {
        const auto &w = wanted[i];
        if (!has(fresh, w.id)) continue;
        w.item->setParentItem(this); w.item->setParent(this);
        if (below) w.item->stackBefore(away[0].item);
        else for (qsizetype k = i + 1; k < wanted.size(); ++k) if (has(old, wanted[k].id)) { w.item->stackBefore(wanted[k].item); break; }
        const auto t = entering(w.id);
        if (animated && !isInstant(t) && !below) { w.item->arrive(t); settle(w.item, lengthOf(t)); }
    }
    for (const auto &g : std::as_const(away)) {
        const auto t = swaps ? entering(fresh[0].id) : exiting(g.id);
        if (!animated || isInstant(t)) { delete g.item; continue; }
        g.item->leave(t, swaps && covers(t.kind) && fresh[0].item->isOpaque());
        gone.append(g.item);
        settle(g.item, lengthOf(t));
    }
    // Someone skipping through slides quickly must not pile up full-screen layers.
    gone.removeIf([](const auto &p) { return !p; });
    while (gone.size() > 6) remove(gone.first());
}
/// Clears up behind a transition, once it was seen to its end or nobody draws it.
void LayerStack::settle(MovingItem *i, double length, int tries)
{
    if (!tries) movesUntil = qMax(movesUntil, steadySeconds() + length + 0.1);
    QTimer::singleShot(int((tries ? 0.1 : length + 0.06) * 1000), i, [this, i, length, tries] {
        if (!i->isDone() && tries < 10) { settle(i, length, tries + 1); return; }
        if (gone.contains(i)) remove(i); else i->rest();
    });
}
void LayerStack::remove(MovingItem *i) { gone.removeAll(i); delete i; }
bool LayerStack::isMoving() const { return steadySeconds() < movesUntil; }

} // namespace amvon
