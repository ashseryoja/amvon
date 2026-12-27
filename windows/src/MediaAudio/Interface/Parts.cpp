#include "Parts.h"
#include "Desk.h"
#include <QPainterPath>
#include <QPainter>
#include <QCollator>
#include <QQuickWindow>
#include <QSGSimpleTextureNode>

namespace amvon::mediaui {

// MARK: Words and signs

QString title(PlaybackMode m) { return m == PlaybackMode::Stop ? QStringLiteral("Play once and hold") : m == PlaybackMode::Loop ? QStringLiteral("Loop") : QStringLiteral("Play the next one"); }
QString symbol(PlaybackMode m) { return m == PlaybackMode::Stop ? QStringLiteral("arrow.right.to.line") : m == PlaybackMode::Loop ? QStringLiteral("repeat") : QStringLiteral("text.line.first.and.arrowtriangle.forward"); }
QString title(DJRules::Ending e) { return e == DJRules::Ending::Next ? QStringLiteral("Play the next one") : e == DJRules::Ending::Back ? QStringLiteral("Bring back the music before") : QStringLiteral("Stop"); }
QString symbol(DJRules::Ending e) { return e == DJRules::Ending::Next ? QStringLiteral("infinity") : e == DJRules::Ending::Back ? QStringLiteral("arrow.uturn.backward") : QStringLiteral("arrow.right.to.line"); }
QString use(DJRules::Ending e) { return e == DJRules::Ending::Next ? QStringLiteral("Background") : e == DJRules::Ending::Back ? QStringLiteral("Entrance") : QStringLiteral("Single tracks"); }
QString explanation(DJRules::Ending e) { return e == DJRules::Ending::Next ? QStringLiteral("Plays on by itself, track after track") : e == DJRules::Ending::Back ? QStringLiteral("One track, then back to the music") : QStringLiteral("One track, then silence"); }
QString layerTitle(OutputLayer l)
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
QStringList foldersOf(const QList<MediaPlaylist> &l)
{
    QStringList r;
    for (const auto &p : l) if (p.folder && !r.contains(*p.folder)) r.append(*p.folder);
    QCollator c;
    c.setNumericMode(true); c.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(r.begin(), r.end(), [&](const auto &a, const auto &b) { return c.compare(a, b) < 0; });
    return r;
}
MenuLines mediaChoices(const MediaItem &m, bool inList, const std::function<void(const std::function<void(MediaItem &)> &)> &change)
{
    MenuLines l;
    if (m.kind != MediaItem::Kind::Audio) {
        l << MenuLine::head(QStringLiteral("Size on screen"));
        for (const auto x : {MediaScaling::Fill, MediaScaling::Fit, MediaScaling::Stretch, MediaScaling::FitWithBlur}) l << MenuLine(amvon::title(x), [change, x] { change([x](MediaItem &i) { i.scaling = x; }); }).on(m.scaling == x);
    }
    const auto ends = mediaEndChoices(m.kind, inList);
    if (ends.isEmpty()) return l;
    l << MenuLine::head(m.kind == MediaItem::Kind::Image ? QStringLiteral("Time on screen") : QStringLiteral("Playback"));
    const auto times = m.kind != MediaItem::Kind::Image && m.playback == PlaybackMode::Loop ? m.settings().loopCount : std::nullopt;
    for (const auto e : ends) l << MenuLine(amvon::title(e, m), [change, e, inList] { change([e, inList](MediaItem &i) { if (mediaEndChoices(i.kind, inList).contains(e)) apply(e, i); }); }).on(!times && mediaEnd(m) == e);
    if (times) l << MenuLine(QStringLiteral("Loop %1 times").arg(*times), [] {}).on(true);
    return l;
}
MenuLines commandChoices(AppContext *c, const std::function<void(const std::optional<Command> &)> &choose)
{
    auto *w = c->workspace();
    const auto one = [&](const QString &t, const Command &x) { return MenuLine(t, [choose, x] { choose(x); }); };
    MenuLines l{MenuLine(QStringLiteral("Do nothing"), [choose] { choose(std::nullopt); }), MenuLine::line(), one(QStringLiteral("Next slide"), Command::nextSlide()), one(QStringLiteral("Previous slide"), Command::previousSlide())};
    MenuLines clear{one(QStringLiteral("Everything"), Command::clearAll())};
    for (const auto &[layer, n] : json::Names<OutputLayer>::list()) if (layer != OutputLayer::Mask) clear << one(layerTitle(layer), Command::clear(layer));
    l << MenuLine::menu(QStringLiteral("Clear"), clear);
    const auto add = [&](const QString &t, const MenuLines &all) { if (!all.isEmpty()) l << MenuLine::menu(t, all); };
    MenuLines macros, looks, showTimer, hideTimer, start, stop, showProp, hideProp, play;
    for (const auto &x : w->macros.items()) macros << one(x.name, Command::macro(x.id, x.name));
    for (const auto &x : w->looks.items()) looks << one(x.name, Command::look(x.id));
    for (const auto &x : w->timers.items()) {
        showTimer << one(x.name, Command::showTimer(x.id, true)); hideTimer << one(x.name, Command::showTimer(x.id, false));
        start << one(x.name, Command::timer(x.id, Command::TimerCommand::Start)); stop << one(x.name, Command::timer(x.id, Command::TimerCommand::Stop));
    }
    for (const auto &x : w->props.items()) { showProp << one(x.name, Command::prop(x.id, true)); hideProp << one(x.name, Command::prop(x.id, false)); }
    for (const auto &p : w->media.items()) for (const auto &i : p.items) {
        // Settings stay in the bin; a marker needs only the reference. This also keeps items from nesting into each other.
        MediaItem bare(i.name, i.path, i.kind);
        bare.id = i.id; bare.isForeground = i.isForeground;
        play << one(i.name, i.kind == MediaItem::Kind::Input ? Command::videoInput(i.id) : i.kind == MediaItem::Kind::Audio ? Command::audio(bare) : Command::media(bare));
    }
    add(QStringLiteral("Macro"), macros); add(QStringLiteral("Look"), looks);
    add(QStringLiteral("Show timer"), showTimer); add(QStringLiteral("Hide timer"), hideTimer); add(QStringLiteral("Start timer"), start); add(QStringLiteral("Stop timer"), stop);
    add(QStringLiteral("Show prop"), showProp); add(QStringLiteral("Hide prop"), hideProp); add(QStringLiteral("Play"), play);
    return l << MenuLine::line() << one(QStringLiteral("Start recording"), Command::record(true)) << one(QStringLiteral("Stop recording"), Command::record(false));
}
QString title(AppContext *c, const Command *x)
{
    if (!x) return QStringLiteral("Do nothing");
    auto *w = c->workspace();
    const auto named = [](const auto *found, const QString &otherwise) { return found ? found->name : otherwise; };
    using K = Command::Kind;
    switch (x->kind) {
    case K::NextSlide: return QStringLiteral("Next slide");
    case K::PreviousSlide: return QStringLiteral("Previous slide");
    case K::ClearAll: return QStringLiteral("Clear everything");
    case K::Clear: return QStringLiteral("Clear ") + layerTitle(x->layer).toLower();
    case K::Macro: return QStringLiteral("Macro: ") + x->name;
    case K::Look: return QStringLiteral("Look: ") + named(w->looks.find(x->id), QStringLiteral("missing"));
    case K::Timer: return (x->timerCommand == Command::TimerCommand::Start ? QStringLiteral("Start ") : x->timerCommand == Command::TimerCommand::Stop ? QStringLiteral("Stop ") : QStringLiteral("Reset ")) + named(w->timers.find(x->id), QStringLiteral("missing timer"));
    case K::ShowTimer: return (x->on ? QStringLiteral("Show ") : QStringLiteral("Hide ")) + named(w->timers.find(x->id), QStringLiteral("missing timer"));
    case K::Prop: return (x->on ? QStringLiteral("Show ") : QStringLiteral("Hide ")) + named(w->props.find(x->id), QStringLiteral("missing prop"));
    case K::Media: case K::Audio: return QStringLiteral("Play ") + (x->item ? x->item->name : QString());
    case K::VideoInput: { for (const auto &p : w->media.items()) for (const auto &i : p.items) if (i.id == x->id) return QStringLiteral("Show ") + i.name; return QStringLiteral("Show missing input"); }
    case K::Record: return x->on ? QStringLiteral("Start recording") : QStringLiteral("Stop recording");
    default: return QStringLiteral("Another command");
    }
}

// MARK: Pictures

/// The part of a picture that is seen, within the round corners of the whole.
static QImage rounded(const QImage &p, const QRectF &seen, const QRectF &whole, double corner)
{
    QImage r(p.size(), QImage::Format_ARGB32_Premultiplied);
    r.fill(Qt::transparent);
    QPainter g(&r);
    g.setRenderHint(QPainter::Antialiasing);
    QPainterPath shape;
    shape.addRoundedRect(whole, corner, corner);
    g.setClipRect(seen.adjusted(-2, -2, 2, 2));
    g.fillPath(shape, QBrush(p));
    return r;
}
void MediaThumb::setItem(const QVariant &v)
{
    const auto i = v.value<MediaItem>();
    if (i == media) return;
    const bool isOther = i.path != media.path || i.inPoint != media.inPoint || i.kind != media.kind;
    media = i;
    emit itemChanged();
    if (!isOther) { update(); return; }
    auto *d = MediaDesk::instance();
    if (!d) return;
    if (!heard) heard = connect(&d->engine->catalog, &MediaCatalog::changed, this, [this](const QString &path) { if (path == media.path) look(); });
    look();
}
void MediaThumb::look()
{
    auto *d = MediaDesk::instance();
    if (!d) return;
    const int now = ++turn;
    if (media.path.isEmpty() || media.kind == MediaItem::Kind::Audio || media.kind == MediaItem::Kind::Input) { take({}); return; }
    const auto i = d->engine->catalog.thumbnail(media, this, [this, now](const QImage &p) { if (now == turn) take(p); });
    if (!i.isNull()) take(i); else if (!picture.isNull()) take({});
}
void MediaThumb::take(const QImage &i)
{
    if (i.cacheKey() == picture.cacheKey()) return;
    const bool was = hasPicture();
    picture = i; isNew = true;
    if (was != hasPicture()) emit pictureChanged();
    update();
}
QSGNode *MediaThumb::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    auto *n = static_cast<QSGSimpleTextureNode *>(old);
    if (picture.isNull() || width() <= 0 || height() <= 0) { delete n; isNew = true; return nullptr; }
    const QSizeF size = picture.size(), room(width(), height());
    QRectF from(QPointF(), size), to(QPointF(), room);
    if (media.scaling == MediaScaling::Fill) { const auto part = room.scaled(size, Qt::KeepAspectRatio); from = QRectF(QPointF((size.width() - part.width()) / 2, (size.height() - part.height()) / 2), part); }
    else { const auto part = size.scaled(room, Qt::KeepAspectRatio); to = QRectF(QPointF((room.width() - part.width()) / 2, (room.height() - part.height()) / 2), part); }
    if (!n) { n = new QSGSimpleTextureNode; n->setOwnsTexture(true); n->setFiltering(QSGTexture::Linear); isNew = true; }
    if (isNew || (corner > 0 && made != room)) {
        // Corners are cut at the edges of the item; a picture that leaves room at its sides keeps its own.
        auto *t = window()->createTextureFromImage(corner > 0 ? rounded(picture, from, QRectF(QPointF(-to.x(), -to.y()) * (from.width() / to.width()) + from.topLeft(), room * (from.width() / to.width())), corner * from.width() / to.width()) : picture, QQuickWindow::TextureHasMipmaps);
        t->setMipmapFiltering(QSGTexture::Linear);
        n->setTexture(t);
        isNew = false; made = room;
    }
    n->setSourceRect(from); n->setRect(to);
    const auto &o = media.settings();
    n->setTextureCoordinatesTransform((o.flipHorizontal ? QSGSimpleTextureNode::MirrorHorizontally : QSGSimpleTextureNode::NoTransform) | (o.flipVertical ? QSGSimpleTextureNode::MirrorVertically : QSGSimpleTextureNode::NoTransform));
    return n;
}

FeedView::FeedView(QQuickItem *parent) : QQuickItem(parent) { if (auto *d = MediaDesk::instance()) connect(d->engine, &MediaEngine::sessionsChanged, this, &FeedView::look); }
void FeedView::setInput(const QString &i) { if (i == id) return; id = i; emit changed(); look(); }
void FeedView::look()
{
    auto *d = MediaDesk::instance();
    if (!d || id.isEmpty()) return;
    const auto s = d->engine->session(QUuid(id));
    show(s ? s->feed : nullptr);
}
void FeedView::show(const std::shared_ptr<SurfaceFeed> &f)
{
    if (f == feed) return;
    if (picture) { picture->setParentItem(nullptr); picture->deleteLater(); }
    feed = f;
    if (f) picture = SurfaceItem::make(f, this);
    emit changed();
}

} // namespace amvon::mediaui
