#include "OutputView.h"
#include "Core/DayTime.h"
#include "OutputLayers.h"
#include <QPainter>
#include <QTimer>
#include <array>
#include <cmath>

namespace amvon {

namespace {
/// The layers of an audience screen, bottom to top. The announcements bring a picture of their own, which has its place right under their slide.
/// A video input has two places, under the media and over it.
enum Plane { Input, Media, InputInFront, Slide, AnnouncementMedia, Announcements, Props, Timers, Mask, planes };

/// Everything on air for one audience screen.
class Audience : public QQuickItem {
public:
    Audience(QQuickItem *parent, AppContext *c) : QQuickItem(parent), context(c)
    {
        setClip(true);
        for (auto &s : stacks) s = new LayerStack(this);
    }
    QUuid screen;
    std::optional<LookSpec> look;
    std::array<LayerStack *, planes> stacks;

    void clear() { last.reset(); for (auto *s : stacks) s->commit({}, false, cut, cut); pending.clear(); mediaOptions.clear(); prepared.clear(); }
    void resize(const QSizeF &size, double r)
    {
        setSize(size); ratio = r;
        for (auto *s : stacks) { s->setSize(size); for (const auto &n : s->shown()) fit(n.item); for (const auto &n : s->leaving()) if (n) fit(n); }
    }
    void sharpen(bool now)
    {
        const LiveValues live(context);
        each([&](SlideNode *n) { n->sharpen(live, now); });
    }
    /// Only what ticks: timers, countdowns, clocks.
    void tick() { const LiveValues live(context); each([&](SlideNode *n) { if (n->plan().isLive) n->update(live, false); }); }
    bool isLive() const { bool r = false; each([&](SlideNode *n) { r = r || n->plan().isLive; }); return r; }
    bool followsClock() const { bool r = false; each([&](SlideNode *n) { r = r || n->plan().followsClock; }); return r; }
    bool isMoving() const
    {
        bool r = false;
        for (auto *s : stacks) { r = r || s->isMoving(); for (const auto &n : s->shown()) if (auto *m = qobject_cast<MediaNode *>(n.item)) r = r || (m->moves && m->moves()); }
        each([&](SlideNode *n) { r = r || n->isMoving(); });
        return r;
    }
    void refresh(bool now, bool animated);
private:
    struct Item { QString id; int step; Transition transition; std::function<ProSlide()> slide; };
    static Transition cut(const QString &) { return {Transition::Kind::Cut, 0}; }
    template<class F> void each(F f) const { for (auto *s : stacks) for (const auto &n : s->shown()) if (auto *x = qobject_cast<SlideNode *>(n.item)) f(x); }
    void fit(MovingItem *i) { if (auto *s = qobject_cast<SlideNode *>(i)) s->resize(size(), ratio); else { i->setPictureSize(size()); for (auto *c : i->body()->childItems()) c->setSize(size()); } }
    void slides(Plane p, const QList<Item> &items, const std::optional<Transition> &leaving, const std::optional<Transition> &change, const LiveValues &live, bool now, bool animated);
    struct Surface { QString id; MediaOptions options; bool solid = false, stacked = false; std::function<QQuickItem *(QQuickItem *)> make; std::function<bool()> moves; };
    void media(Plane p, const std::optional<Surface> &s, const std::optional<Transition> &change, bool animated);
    Surface surface(const LiveMedia &m, OutputLayer layer) const;

    AppContext *context;
    double ratio = 1;
    std::optional<LookSpec::Screen> last;
    /// The newest request per layer; an older one that finishes drawing later is dropped.
    QHash<int, int> requests;
    QHash<int, QStringList> pending;
    QHash<int, MediaOptions> mediaOptions;
    /// A prop leaves the way it came, also after it was removed from the list.
    QHash<QString, Transition> propTransitions;
    Transition timerTransition;
    QString prepared;
};

Audience::Surface Audience::surface(const LiveMedia &m, OutputLayer layer) const
{
    const auto &i = m.item;
    const auto o = i.settings();
    const bool fills = i.scaling == MediaScaling::Fill || i.scaling == MediaScaling::Stretch;
    return {text(m.stamp), o, i.kind == MediaItem::Kind::Video && i.scaling != MediaScaling::Fit, !fills || o.softLoop > 0 || !o.effects.isNeutral(),
            [c = context, m](QQuickItem *parent) { return c->mediaSurfaces ? c->mediaSurfaces->makeItem(m, parent) : nullptr; },
            [c = context, layer, kind = i.kind] { if (kind != MediaItem::Kind::Video) return false; const auto s = c->playback ? c->playback->playback(layer) : std::nullopt; return !s || s->isPlaying; }};
}
void Audience::refresh(bool now, bool animated)
{
    if (width() < 1 || height() < 1) return;
    const auto &on = *context->live();
    const auto &ws = *context->workspace();
    const auto whole = look ? *look : context->look();
    const auto own = whole.screen(screen);
    const LiveValues live(context);
    // A change of Look moves everything it affects with the Look's own transition.
    const std::optional<Transition> change = last && *last != own ? std::optional(whole.transition) : std::nullopt;
    last = own;
    const auto shows = [&](OutputLayer l) { return own.layers.contains(l); };

    media(Media, shows(OutputLayer::Media) && on.media() ? std::optional(surface(*on.media(), OutputLayer::Media)) : std::nullopt, change, animated);
    media(AnnouncementMedia, shows(OutputLayer::Announcements) && on.announcementMedia() ? std::optional(surface(*on.announcementMedia(), OutputLayer::Announcements)) : std::nullopt, change, animated);
    std::optional<Surface> input;
    bool inFront = false;
    if (const auto id = on.videoInput()) {
        inFront = context->mediaSurfaces && context->mediaSurfaces->isInFront(*id);
        if (shows(OutputLayer::VideoInput)) input = Surface{text(*id), {}, true, false, [c = context, id = *id](QQuickItem *parent) { return c->mediaSurfaces ? c->mediaSurfaces->makeInputItem(id, parent) : nullptr; }, [] { return true; }};
    }
    media(Input, inFront ? std::nullopt : input, change, animated);
    media(InputInFront, inFront ? input : std::nullopt, change, animated);

    // The style of a screen is meant for the words of the main slides. Announcements look the way they were made.
    const auto theme = ThemeSource::shared()->slide(own.theme, ws);
    const QString style = own.theme ? own.theme->theme + u'/' + own.theme->slideID : QString();
    QList<Item> items;
    if (const auto &s = on.slide(); s && shows(OutputLayer::Slide))
        items = {{text(s->stamp) + style, s->buildStep, builds::ownTransition(s->slide).value_or(on.slideTransition()), [theme, slide = s->slide, fits = s->fits, verses = on.scriptureLook()] { return ThemeSource::apply(theme, slide, fits, verses); }}};
    slides(Slide, items, on.slideTransition(), change, live, now, animated);
    items.clear();
    if (const auto &s = on.announcement(); s && shows(OutputLayer::Announcements)) items = {{text(s->stamp), s->buildStep, builds::ownTransition(s->slide).value_or(on.slideTransition()), [slide = s->slide] { return slide; }}};
    slides(Announcements, items, on.slideTransition(), change, live, now, animated);

    const auto kept = [](const QString &id, const QByteArray &d, const Transition &t) -> std::optional<Item> { const auto s = ThemeSource::decode(d); return s ? std::optional(Item{id, INT_MAX, t, [s = *s] { return s; }}) : std::nullopt; };
    items.clear();
    if (shows(OutputLayer::Props)) for (const auto &id : on.props()) if (const auto *p = ws.props.find(id)) { propTransitions[text(id)] = p->transition; if (const auto i = kept(text(id), p->slide, p->transition)) items.append(*i); }
    slides(Props, items, std::nullopt, change, live, now, animated);
    items.clear();
    if (const auto &t = on.shownTimer(); t && shows(OutputLayer::Timers)) { timerTransition = t->transition; items = {{text(t->id), INT_MAX, t->transition, [slide = t->slide] { return slide; }}}; }
    slides(Timers, items, timerTransition, change, live, now, animated);
    items.clear();
    if (own.mask) if (const auto *m = ws.masks.find(*own.mask)) if (const auto i = kept(text(m->id), m->slide, {Transition::Kind::Cut, 0})) items.append(*i);
    slides(Mask, items, Transition{Transition::Kind::Cut, 0}, change, live, now, animated);

    // The next slide is drawn ahead, so it appears the moment it is asked for.
    if (const auto &s = on.slide(); s && s->next && !now && shows(OutputLayer::Slide)) {
        const QString key = s->next->id() + style + QStringLiteral("%1 %2 %3").arg(width()).arg(height()).arg(ratio);
        if (key != prepared) {
            prepared = key;
            QTimer::singleShot(150, this, [this, theme, next = *s->next, fits = s->nextFits, verses = on.scriptureLook(), key] {
                if (key == prepared) SlideNode::prepare(ThemeSource::apply(theme, next, fits, verses), size(), ratio, LiveValues(context), context);
            });
        }
    }
}
void Audience::slides(Plane p, const QList<Item> &items, const std::optional<Transition> &leaving, const std::optional<Transition> &change, const LiveValues &live, bool now, bool animated)
{
    auto *stack = stacks[size_t(p)];
    QStringList ids, there;
    for (const auto &i : items) ids.append(i.id);
    for (const auto &s : stack->shown()) there.append(s.id);
    // Keep what is already there, and correct it in place when only its content changed.
    for (const auto &i : items) {
        auto *n = static_cast<SlideNode *>(stack->item(i.id));
        if (!n) continue;
        const auto s = i.slide();
        if (!n->source() || *n->source() != s || (now && n->isDrawing())) n->show(s, qMin(i.step, BuildSchedule(s).clicks), live, now);
        else { n->update(live, now); n->advance(qMin(i.step, n->plan().builds.clicks)); }
    }
    int &request = requests[p];
    if (ids == there) { if (pending.remove(p)) ++request; return; }
    if (const auto w = pending.constFind(p); !now && w != pending.constEnd() && *w == ids) return; // already being drawn
    const int mine = ++request;
    pending[p] = ids;
    struct Waiting { QList<LayerStack::Shown> nodes; QList<std::pair<QPointer<SlideNode>, Item>> fresh; qsizetype missing = 0; bool isDone = false; ~Waiting() { if (!isDone) for (const auto &f : fresh) delete f.first.data(); } };
    auto w = std::make_shared<Waiting>();
    for (const auto &i : items) {
        if (auto *n = stack->item(i.id)) { w->nodes.append({i.id, n}); continue; }
        auto *n = new SlideNode(context);
        n->setParent(this); // until it is shown
        n->resize(size(), ratio);
        w->nodes.append({i.id, n}); w->fresh.append({n, i}); ++w->missing;
    }
    const auto finish = [this, stack, p, mine, items, leaving, change, animated](Waiting &w) {
        if (requests.value(p) != mine) return;
        pending.remove(p);
        w.isDone = true;
        stack->commit(w.nodes, animated, [&](const QString &id) { if (change) return *change; for (const auto &i : items) if (i.id == id) return i.transition; return Transition(); },
                      [&](const QString &id) { return change ? *change : leaving ? *leaving : propTransitions.value(id, Transition()); });
    };
    if (w->fresh.isEmpty()) { finish(*w); return; }
    // The nodes hold on to what waits for them until they have their pictures; a request that was overtaken goes with the last of them.
    const auto fresh = w->fresh;
    for (const auto &[n, i] : fresh) {
        const auto s = i.slide();
        n->show(s, qMin(i.step, BuildSchedule(s).clicks), live, now, [w, finish] { if (--w->missing == 0) finish(*w); });
    }
}
void Audience::media(Plane p, const std::optional<Surface> &s, const std::optional<Transition> &change, bool animated)
{
    auto *stack = stacks[size_t(p)];
    const QString there = stack->shown().isEmpty() ? QString() : stack->shown().first().id;
    if ((s ? s->id : QString()) == there) return;
    const auto usual = context->live()->mediaTransition();
    const auto timed = [&](const std::optional<double> &seconds) { return seconds ? Transition{usual.kind == Transition::Kind::Cut ? Transition::Kind::Dissolve : usual.kind, *seconds} : usual; };
    const auto old = mediaOptions.value(p);
    QList<LayerStack::Shown> nodes;
    if (s) {
        auto *n = new MediaNode(s->solid, s->stacked);
        n->setPictureSize(size());
        if (auto *i = s->make(n->body())) { i->setParentItem(n->body()); i->setSize(size()); n->moves = s->moves; nodes.append({s->id, n}); }
        else delete n;
    }
    // Without a picture yet, the next update tries again.
    if (nodes.isEmpty() && stack->shown().isEmpty()) return;
    mediaOptions[p] = s ? s->options : MediaOptions();
    stack->commit(nodes, animated, [&](const QString &) { return change ? *change : timed(s ? s->options.fadeIn : std::nullopt); }, [&](const QString &) { return change ? *change : timed(old.fadeOut); });
}

// MARK: Stage
/// What a thread needs to draw a box of a stage layout.
struct BoxJob {
    StageLayoutSpec::Box box;
    StageValues::Value value;
    double pixels = 1;
    QList<PartJob> slide;
    Picture draw() const;
};
Picture BoxJob::draw() const
{
    const double w = box.frame.width * pixels, h = box.frame.height * pixels;
    if (w < 1 || h < 1) return {};
    const QRectF all(0, 0, box.frame.width, box.frame.height);
    using K = StageValues::Value::Kind;
    const auto fitted = [&](const QSizeF &s) { const double k = qMin(w / qMax(s.width(), 1.0), h / qMax(s.height(), 1.0)); return QRectF((w - s.width() * k) / 2, (h - s.height() * k) / 2, s.width() * k, s.height() * k); };
    const QSize whole(qRound(w), qRound(h));
    const auto sheet = [&] { QImage i(whole, QImage::Format_ARGB32_Premultiplied); i.fill(Qt::transparent); return i; };
    switch (value.kind) {
    case K::Nothing: case K::Screen: return {};
    case K::Text: {
        if (value.text.isEmpty()) return {};
        TextStyle t;
        t.character.font = fontbook::postScriptName(box.font); t.character.size = box.size; t.character.color = value.color.value_or(box.color);
        t.paragraph.alignment = ProElement::Alignment(box.alignment);
        const RichText words(value.text, t);
        ProElement e({}, {0, 0, box.frame.width, box.frame.height}, words.rtf());
        TextFit(box).put(e);
        ProSlide s(ProSize{box.frame.width, box.frame.height});
        s.setElements({e});
        SlideRenderer r;
        r.drawsBackground = false;
        return {r.draw(s, whole), all};
    }
    case K::Slide: {
        QImage i = sheet();
        const auto s = value.slide.size();
        const QRectF at = fitted(s.size());
        QPainter p(&i);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.fillRect(at, value.slide.drawsBackground() ? value.slide.background().color() : QColor(Qt::black));
        const double k = at.width() / qMax(s.width, 1.0);
        for (const auto &j : slide) if (const auto q = j.draw(); !q.isEmpty()) p.drawImage(QRectF(at.x() + q.frame.x() * k, at.y() + q.frame.y() * k, q.frame.width() * k, q.frame.height() * k), q.image);
        return {i, all};
    }
    case K::File: {
        QImage i = sheet();
        QPainter p(&i);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        if (value.text.endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive)) return {};
        const auto image = ImageCache::shared().image(value.text);
        if (image.isNull()) return {};
        p.drawImage(fitted(image.size()), image);
        return {i, all};
    }
    }
    return {};
}
class StageBox : public QQuickItem {
public:
    StageBox(QQuickItem *parent, AppContext *c) : QQuickItem(parent), context(c), picture(new PictureItem(this)) { setClip(true); }
    void show(const StageLayoutSpec::Box &b, const StageValues &values, double pixels, double scale, bool now);
    bool isMoving() const { return screen && screen->isMoving(); }
private:
    struct State { StageLayoutSpec::Box box; StageValues::Value value; double pixels = 0; QStringList live; bool operator==(const State &) const = default; };
    AppContext *context;
    PictureItem *picture;
    OutputView *screen = nullptr;
    std::optional<State> state;
    bool isDrawing = false;
};
/// `pixels`: per unit of the layout, `scale`: points per unit.
void StageBox::show(const StageLayoutSpec::Box &b, const StageValues &values, double pixels, double scale, bool now)
{
    using K = StageValues::Value::Kind;
    const auto v = values.value(b.content);
    const LiveValues live(context);
    State next{b, v, pixels, v.kind == K::Slide ? live.signature(v.slide) : QStringList()};
    picture->setSize(size());
    if (v.kind == K::Screen) {
        if (!screen) { screen = new OutputView(this); screen->setScreen(v.screen); }
        const auto *s = context->workspace()->screens.find(v.screen);
        const ProSize own = s ? s->size : ProSize();
        const double k = qMin(b.frame.width / qMax(own.width, 1.0), b.frame.height / qMax(own.height, 1.0)) * scale;
        screen->setScreen(v.screen);
        screen->setSize(QSizeF(own.width * k, own.height * k));
        screen->setPosition(QPointF((width() - screen->width()) / 2, (height() - screen->height()) / 2));
        if (now) screen->refresh();
    } else if (screen) { delete screen; screen = nullptr; }
    if (state == next && !(now && isDrawing)) return;
    state = next; isDrawing = true;
    BoxJob job{b, v, pixels, {}};
    if (v.kind == K::Slide) {
        const SlidePlan plan(v.slide);
        const double k = qMin(b.frame.width / plan.canvas.width(), b.frame.height / plan.canvas.height()) * pixels;
        for (auto p : plan.parts) { p.kind = SlidePlan::Part::Kind::Still; const auto c = p.elements.size() == 1 ? live.content(p.elements.first(), v.slide) : LiveContent(); job.slide += SlideNode::jobs(p, c, plan, k, context).jobs; } // scrolling text stands still in a small picture
    }
    renderqueue::run(QList<std::function<Picture()>>{[job] { return job.draw(); }}, now, this, [this, next](const QList<Picture> &p) { if (state != next) return; isDrawing = false; picture->setImage(p.first().image); });
}
/// The layout a stage screen shows, box by box: only a box whose value changed is drawn again.
class Stage : public QQuickItem {
public:
    Stage(QQuickItem *parent, AppContext *c) : QQuickItem(parent), context(c) { setClip(true); }
    QUuid screen;
    std::optional<StageLayoutSpec> layout;
    StageLayoutSpec spec() const { return layout ? *layout : StageValues::layout(screen, *context->workspace()); }
    void refresh(bool now, double ratio)
    {
        const auto l = spec();
        const double w = qMax(1.0, l.size.width), h = qMax(1.0, l.size.height), k = qMin(width() / w, height() / h);
        const auto snap = [&](double v) { return std::round(v * ratio) / ratio; };
        const QPointF origin(snap((width() - w * k) / 2), snap((height() - h * k) / 2));
        const StageValues values(context);
        followsClock = false;
        QHash<QUuid, StageBox *> left = boxes;
        StageBox *before = nullptr;
        for (const auto &b : l.boxes) {
            auto *&n = boxes[b.id];
            if (!n) n = new StageBox(this, context);
            left.remove(b.id);
            if (before) n->stackAfter(before);
            before = n;
            const QPointF from(snap(origin.x() + b.frame.x * k), snap(origin.y() + b.frame.y * k));
            n->setPosition(from);
            n->setSize(QSizeF(qRound(qMax(1.0, b.frame.width) * k * ratio), qRound(qMax(1.0, b.frame.height) * k * ratio)) / ratio);
            n->show(b, values, k * ratio, k, now);
            using T = StageLayoutSpec::Content::Type;
            const auto &s = context->live()->slide();
            followsClock = followsClock || b.content.type == T::Clock || (s && ((b.content.type == T::CurrentSlideImage && LiveValues::followsClock(s->slide)) || (b.content.type == T::NextSlideImage && s->next && LiveValues::followsClock(*s->next))));
        }
        for (auto i = left.cbegin(); i != left.cend(); ++i) { boxes.remove(i.key()); delete i.value(); }
    }
    bool isMoving() const { for (auto *b : boxes) if (b->isMoving()) return true; return false; }
    bool followsClock = false;
private:
    AppContext *context;
    QHash<QUuid, StageBox *> boxes;
};
} // namespace

// MARK: View
struct OutputView::Private {
    AppContext *context = AppContext::instance();
    OutputView *view;
    QUuid screen;
    std::optional<LookSpec> look;
    std::optional<StageLayoutSpec> layout;
    bool isKey = false;
    ColorItem *ground;
    Audience *audience = nullptr;
    Stage *stage = nullptr;
    QTimer clock, rest;
    bool isWaiting = false, isStale = false, needsAll = false;

    explicit Private(OutputView *v) : view(v), ground(new ColorItem(v)) {}
    const ScreenSpec *spec() const { return context ? context->workspace()->screens.find(screen) : nullptr; }
    double ratio() const { return view->window() ? view->window()->effectiveDevicePixelRatio() : 1; }
    bool isSeen() const { return view->window() && view->isVisible(); }
    /// The place of the picture: the whole item, or as much of it as keeps the proportions of the screen.
    QRectF place(const ProSize &own) const
    {
        const double w = view->width(), h = view->height(), k = qMin(w / qMax(own.width, 1.0), h / qMax(own.height, 1.0)), r = ratio();
        QSizeF s(own.width * k, own.height * k);
        // A missing pixel is one of rounding, not of proportions.
        if (w - s.width() < 1.5 / r) s.setWidth(w);
        if (h - s.height() < 1.5 / r) s.setHeight(h);
        const auto snap = [&](double v) { return std::round(v * r) / r; };
        return QRectF(snap((w - s.width()) / 2), snap((h - s.height()) / 2), s.width(), s.height());
    }
    void schedule(bool all) { needsAll = needsAll || all; if (isWaiting) return; isWaiting = true; QMetaObject::invokeMethod(view, [this] { isWaiting = false; const bool all = std::exchange(needsAll, false); if (!isSeen()) { isStale = true; return; } if (all) update(false, true); else tick(); }, Qt::QueuedConnection); }
    void tick() { const RenderStatistics::Main count; if (stage) stage->refresh(false, ratio()); if (audience) audience->tick(); followClock(); }
    void update(bool now, bool animated)
    {
        if (!context || view->width() < 1 || view->height() < 1) return;
        if (!isSeen() && !now) { isStale = true; return; }
        const RenderStatistics::Main count;
        const auto *s = spec();
        const bool isStage = layout || (s && s->isStage);
        QRectF at;
        QColor color;
        if (isStage) {
            delete audience; audience = nullptr;
            if (!stage) stage = new Stage(view, context);
            stage->screen = screen; stage->layout = layout;
            const auto l = stage->spec();
            at = QRectF(0, 0, view->width(), view->height()); color = l.background.color();
            stage->setPosition(at.topLeft()); stage->setSize(at.size());
            stage->refresh(now, ratio());
        } else {
            delete stage; stage = nullptr;
            const bool isNew = !audience;
            if (isNew) audience = new Audience(view, context);
            if (audience->screen != screen) { audience->clear(); audience->screen = screen; }
            audience->look = look;
            at = place(s ? s->size : ProSize()); color = (s ? s->background : ProColor::black()).color();
            audience->setPosition(at.topLeft());
            if (isNew || audience->size() != at.size()) audience->resize(at.size(), ratio()); // the screen got other proportions
            audience->refresh(now, animated && !isNew);
        }
        ground->setPosition(at.topLeft()); ground->setSize(at.size());
        ground->setColor(isKey ? QColor(Qt::transparent) : color);
        isStale = false;
        followClock();
    }
    /// A second passes unnoticed by `LiveState`. This runs only while something on air shows the time.
    void followClock()
    {
        const bool on = isSeen() && ((stage && stage->followsClock) || (audience && audience->followsClock()));
        if (!on) { clock.stop(); return; }
        const double t = wallSeconds();
        clock.start(qMax(1, int(std::ceil((std::floor(t) + 1 - t) * 1000)) + 2));
    }
    void resize()
    {
        if (view->width() < 1 || view->height() < 1) return;
        if (!audience && !stage) { update(false, false); return; }
        if (audience) { const auto *s = spec(); const auto at = place(s ? s->size : ProSize()); audience->setPosition(at.topLeft()); ground->setPosition(at.topLeft()); ground->setSize(at.size()); audience->resize(at.size(), ratio()); }
        if (stage) { stage->setSize(view->size()); ground->setSize(view->size()); }
        // While a window is being dragged the old pictures are stretched; the sharp ones follow when it rests.
        rest.start(120);
    }
};

OutputView::OutputView(QQuickItem *parent) : QQuickItem(parent), d(std::make_unique<Private>(this))
{
    d->clock.setSingleShot(true); d->clock.setTimerType(Qt::PreciseTimer);
    d->rest.setSingleShot(true);
    connect(&d->clock, &QTimer::timeout, this, [this] { d->tick(); });
    connect(&d->rest, &QTimer::timeout, this, [this] { if (d->audience) { d->audience->refresh(false, true); d->audience->sharpen(false); } if (d->stage) d->stage->refresh(false, d->ratio()); });
    if (!d->context) return;
    const auto *live = d->context->live();
    auto *ws = d->context->workspace();
    const auto all = [this] { d->schedule(true); };
    connect(live, &LiveState::settled, this, all);
    const auto tick = [this] { if (d->stage || (d->audience && d->audience->isLive())) d->schedule(false); };
    connect(live, &LiveState::timersTicked, this, tick);
    connect(live, &LiveState::remainingChanged, this, tick);
    connect(live, &LiveState::timecodeChanged, this, tick);
    for (const StoreBase *s : std::initializer_list<const StoreBase *>{&ws->looks, &ws->screens, &ws->props, &ws->masks, &ws->stageLayouts, &ws->timers, &ws->groupColors}) connect(s, &StoreBase::changed, this, all);
    connect(ThemeSource::shared(), &ThemeSource::changed, this, all);
}
OutputView::~OutputView() = default;
QUuid OutputView::screen() const { return d->screen; }
void OutputView::setScreen(const QUuid &id) { if (id == d->screen) return; d->screen = id; emit screenChanged(); if (d->audience || d->stage) d->update(false, false); else d->schedule(true); }
void OutputView::setLook(const std::optional<LookSpec> &l) { if (l == d->look) return; d->look = l; if (d->audience || d->stage) d->update(false, false); }
void OutputView::setLayout(const std::optional<StageLayoutSpec> &l) { if (l == d->layout) return; d->layout = l; if (d->audience || d->stage) d->update(false, false); else d->schedule(true); }
void OutputView::setKey(bool v) { if (v == d->isKey) return; d->isKey = v; d->update(false, false); }
void OutputView::refresh(bool animated) { d->update(true, animated); if (d->audience) d->audience->sharpen(true); }
bool OutputView::isMoving() const { return (d->audience && d->audience->isMoving()) || (d->stage && d->stage->isMoving()); }
void OutputView::geometryChange(const QRectF &now, const QRectF &before) { QQuickItem::geometryChange(now, before); if (now.size() != before.size()) d->resize(); }
void OutputView::itemChange(ItemChange c, const ItemChangeData &v)
{
    QQuickItem::itemChange(c, v);
    if (c == ItemDevicePixelRatioHasChanged) d->resize();
    if ((c == ItemVisibleHasChanged && v.boolValue) || (c == ItemSceneChange && v.window)) d->schedule(true);
}

} // namespace amvon
