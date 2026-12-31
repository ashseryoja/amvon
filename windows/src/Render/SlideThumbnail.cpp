#include "SlideThumbnail.h"
#include "Core/DayTime.h"
#include "Core/Feature.h"
#include "LiveValues.h"
#include "SlideParts.h"
#include "SlideRenderer.h"
#include <QCoreApplication>
#include <QGuiApplication>
#include <QPainter>
#include <QQuickWindow>
#include <QSGGeometryNode>
#include <QSGMaterial>
#include <QSGTexture>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace amvon {

// MARK: Drawing
/// A slide on every pixel of a picture. Its height is a whole number, so it may be a hair wider or narrower than the slide: then it is stretched by that much instead of leaving an edge.
static QImage drawn(const ProSlide &slide, const QSize &pixels)
{
    const auto canvas = slide.size().size();
    const SlideRenderer r;
    if (canvas.width() <= 0 || canvas.height() <= 0) return r.draw(slide, pixels);
    const double k = qMin(pixels.width() / canvas.width(), pixels.height() / canvas.height());
    const QSizeF own = canvas * k;
    if (own.width() == pixels.width() && own.height() == pixels.height()) return r.draw(slide, pixels);
    if (pixels.width() - own.width() > 2 || pixels.height() - own.height() > 2) return r.draw(slide, pixels);
    QImage i(pixels, QImage::Format_ARGB32_Premultiplied);
    i.fill(Qt::transparent);
    QPainter p(&i);
    p.scale(pixels.width() / own.width(), pixels.height() / own.height());
    r.draw(slide, &p, own);
    return i;
}
static void mix(Thumbnails::Key &k, const WireMessage &m)
{
    for (const auto &f : m.fields) {
        const auto one = [&](size_t seed) { return qHashMulti(seed, f.number, int(f.value.type), f.value.number, f.value.bytes); };
        k.slide = one(size_t(k.slide)); k.check = one(size_t(k.check));
    }
}

// MARK: Pictures and threads
Thumbnails *Thumbnails::shared()
{
    static QPointer<Thumbnails> t;
    if (!t) { t = new Thumbnails; t->setParent(QCoreApplication::instance()); }
    return t;
}
Thumbnails::Thumbnails() : pool(new QThreadPool)
{
    pool->setMaxThreadCount(qBound(2, QThread::idealThreadCount() / 2, 4));
    // What is on air comes first.
    pool->setThreadPriority(QThread::LowPriority);
    if (qGuiApp) connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState s) { if (s == Qt::ApplicationActive) lookAgain(); });
}
void Thumbnails::lookAgain()
{
    if (isLooking) return;
    isLooking = true;
    pool->start([this] {
        const bool any = ImageCache::shared().lookAgain();
        QMetaObject::invokeMethod(this, [this, any] {
            isLooking = false;
            if (!any) return;
            ++turn;
            clear();
            emit replaced();
        }, Qt::QueuedConnection);
    });
}
QImage Thumbnails::ready(const Key &k)
{
    const auto i = pictures.find(k);
    if (i == pictures.end()) return {};
    i->used = ++clock;
    return i->image;
}
QImage Thumbnails::similar(const Key &k)
{
    QSize best;
    for (const auto &s : sizes.value(k.slide)) {
        // Not one of another shape: the same slide may be shown with bars elsewhere.
        if (std::abs(double(s.width()) / s.height() - double(k.size.width()) / k.size.height()) > 0.05) continue;
        const auto distance = [&](const QSize &x) { return std::abs(std::log(double(x.width()) / k.size.width())) - (x.width() >= k.size.width() ? 0.3 : 0); };
        if (best.isEmpty() || distance(s) < distance(best)) best = s;
    }
    return best.isEmpty() ? QImage() : ready({k.slide, k.check, best});
}
void Thumbnails::keep(const Key &k, const QImage &i)
{
    if (i.sizeInBytes() > limit / 4 || pictures.contains(k)) return;
    pictures.insert(k, {i, ++clock});
    sizes[k.slide].append(k.size);
    sum += i.sizeInBytes();
    if (sum <= limit) return;
    // The ones not looked at for longest go, a tenth at a time.
    QList<std::pair<quint64, Key>> all;
    for (auto p = pictures.cbegin(); p != pictures.cend(); ++p) all.append({p->used, p.key()});
    std::sort(all.begin(), all.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    for (const auto &[used, key] : std::as_const(all)) {
        if (sum <= limit / 10 * 9) break;
        sum -= pictures.take(key).image.sizeInBytes();
        auto s = sizes.find(key.slide);
        s->removeAll(key.size);
        if (s->isEmpty()) sizes.erase(s);
    }
}
void Thumbnails::clear() { pictures.clear(); sizes.clear(); sum = 0; }
void Thumbnails::want(SlideThumbnail *who, const Key &k, std::function<QImage()> draw, bool keeps)
{
    forget(who);
    for (auto *l : {&running, &jobs}) for (auto &j : *l) if (j.key == k) { j.who.append(who); j.keeps = j.keeps || keeps; return; }
    jobs.append({k, std::move(draw), keeps, {who}, 0, ++clock});
    ranked = -1;
    next();
}
void Thumbnails::forget(const SlideThumbnail *who)
{
    for (auto *l : {&running, &jobs}) for (auto &j : *l) j.who.removeIf([&](const auto &w) { return !w || w == who; });
    jobs.removeIf([](const Job &j) { return j.who.isEmpty(); });
}
/// How far an item is from being seen, in units of the window; 0: in sight.
static double distance(const QQuickItem *i)
{
    const auto *w = i->window();
    if (!w || !i->isVisible()) return 1e6;
    QRectF r = i->mapRectToScene(i->boundingRect()), seen(0, 0, w->width(), w->height());
    for (const auto *p = i->parentItem(); p; p = p->parentItem()) if (p->clip()) seen &= p->mapRectToScene(p->boundingRect());
    if (seen.isEmpty()) return 1e6;
    if (r.intersects(seen)) return 0;
    const QPointF a = r.center(), b = seen.center();
    return 1 + std::abs(a.x() - b.x()) + std::abs(a.y() - b.y());
}
void Thumbnails::next()
{
    // One more than there are threads, so that none waits for the main thread.
    while (!jobs.isEmpty() && running.size() <= pool->maxThreadCount()) {
        if (const double now = steadySeconds(); ranked < 0 || now > ranked + 0.02) {
            ranked = now;
            for (auto &j : jobs) { j.rank = 1e9; for (const auto &w : std::as_const(j.who)) if (w) j.rank = qMin(j.rank, distance(w)); }
        }
        const auto best = std::min_element(jobs.begin(), jobs.end(), [](const Job &a, const Job &b) { return a.rank != b.rank ? a.rank < b.rank : a.number < b.number; });
        const auto job = *best;
        jobs.erase(best);
        running.append(job);
        pool->start([this, key = job.key, draw = job.draw] {
            const auto i = draw();
            QMetaObject::invokeMethod(this, [this, key, i] {
                ++made;
                const auto at = std::find_if(running.begin(), running.end(), [&](const Job &j) { return j.key == key; });
                if (at == running.end()) return;
                const auto j = *at;
                running.erase(at);
                if (j.keeps) keep(key, i);
                next();
                for (const auto &w : j.who) if (w && w->wanted == key.slide) w->show(i, key.slide);
            }, Qt::QueuedConnection);
        });
    }
}

// MARK: The item
SlideThumbnail::SlideThumbnail(QQuickItem *parent) : QQuickItem(parent)
{
    setFlag(ItemHasContents);
    connect(this, &SlideThumbnail::slideChanged, this, &SlideThumbnail::ask);
    connect(Thumbnails::shared(), &Thumbnails::replaced, this, &SlideThumbnail::ask);
    // While a size slider moves, the picture there is gets scaled. A sharp one is drawn when it rests.
    still.setSingleShot(true); still.setInterval(120);
    connect(&still, &QTimer::timeout, this, &SlideThumbnail::ask);
    // The slide before stays until the new one is drawn, but not for so long that it could be taken for it.
    patience.setSingleShot(true); patience.setInterval(200);
    connect(&patience, &QTimer::timeout, this, &SlideThumbnail::drop);
}
SlideThumbnail::~SlideThumbnail() { if (QCoreApplication::instance()) Thumbnails::shared()->forget(this); }
QVariant SlideThumbnail::slide() const { return current ? QVariant::fromValue(*current) : QVariant(); }
void SlideThumbnail::setSlide(const QVariant &v)
{
    std::optional<ProSlide> s;
    if (v.canConvert<ProSlide>()) if (const auto x = v.value<ProSlide>(); !x.raw.isEmpty()) s = x;
    if (s == current) return;
    current = s;
    said.clear();
    emit slideChanged();
}
void SlideThumbnail::setScreenID(const QString &v) { if (v == screen) return; screen = v; follow(); emit slideChanged(); }
void SlideThumbnail::setVerses(bool v) { if (v == fits) return; fits = v; follow(); emit slideChanged(); }
void SlideThumbnail::setLive(bool v) { if (v == isLive) return; isLive = v; said.clear(); follow(); emit slideChanged(); }
void SlideThumbnail::setRadius(qreal v) { if (v == round) return; round = v; update(); emit radiusChanged(); }
/// Listens to what the picture depends on besides the slide.
void SlideThumbnail::follow()
{
    for (const auto &e : std::as_const(ears)) disconnect(e);
    ears.clear();
    auto *c = AppContext::instance();
    if (!c) return;
    if (!screen.isEmpty()) {
        ears << connect(c->live(), &LiveState::lookChanged, this, &SlideThumbnail::ask) << connect(&c->workspace()->looks, &StoreBase::changed, this, &SlideThumbnail::ask) << connect(ThemeSource::shared(), &ThemeSource::changed, this, &SlideThumbnail::ask);
        if (fits) ears << connect(c->live(), &LiveState::scriptureLookChanged, this, &SlideThumbnail::ask);
    }
    if (isLive) {
        const auto tick = [this, c] { if (current && isVisible() && LiveValues(c).signature(*current) != said) ask(); };
        ears << connect(c->live(), &LiveState::timersTicked, this, tick) << connect(&c->workspace()->timers, &StoreBase::changed, this, tick);
    }
}
void SlideThumbnail::geometryChange(const QRectF &now, const QRectF &before)
{
    QQuickItem::geometryChange(now, before);
    if (now.size() == before.size()) return;
    if (picture.isNull()) ask(); else still.start();
    update();
}
void SlideThumbnail::itemChange(ItemChange change, const ItemChangeData &data)
{
    QQuickItem::itemChange(change, data);
    if (change == ItemSceneChange || change == ItemDevicePixelRatioHasChanged || (change == ItemVisibleHasChanged && data.boolValue && (isAsked || isLive))) ask();
}
void SlideThumbnail::updatePolish()
{
    // Hidden ones wait until they are shown.
    if (!isAsked || !window() || !isVisible()) return;
    auto *work = Thumbnails::shared();
    const QSize px = (size() * window()->effectiveDevicePixelRatio()).toSize();
    if (px.isEmpty() && current) return;
    isAsked = false;
    still.stop();
    if (!current) { work->forget(this); wanted = 0; drop(); return; }

    ProSlide slide = *current;
    std::optional<ProSlide> style;
    bool isLook = false, isKept = true;
    if (auto *c = AppContext::instance()) {
        if (isLive) {
            const LiveValues now(c);
            said = now.signature(slide);
            slide = now.withTimers(slide);
            isKept = false;
        }
        if (const QUuid id(screen); !id.isNull()) {
            style = fits ? c->live()->scriptureLook() : std::nullopt;
            isLook = style.has_value();
            if (!isLook) style = ThemeSource::shared()->slide(c->look().screen(id).theme, *c->workspace());
        }
    }
    Thumbnails::Key key{1 + 2 * work->turn, 2 + 2 * work->turn, px};
    mix(key, slide.raw);
    if (style) { mix(key, style->raw); key.slide += isLook ? 3 : fits ? 2 : 1; key.check += isLook ? 3 : fits ? 2 : 1; }
    else if (fits && !screen.isEmpty()) { key.slide += 4; key.check += 4; }
    wanted = key.slide;
    next = slide.id();
    if (const auto i = work->ready(key); !i.isNull()) { work->forget(this); show(i, key.slide); return; }
    if (shown != key.slide) {
        // Small or large, but at once.
        if (const auto i = work->similar(key); !i.isNull()) show(i, key.slide);
        else if (!picture.isNull() && !patience.isActive() && !sameID(slide.id(), subject)) patience.start();
    }
    const bool dresses = style || (fits && !screen.isEmpty());
    work->want(this, key, [slide, style, isLook, dresses, f = fits, px] {
        return drawn(!dresses ? slide : isLook ? theming::scripture(*style, slide) : f ? theming::fit(style, slide) : theming::apply(style, slide), px);
    }, isKept);
}
void SlideThumbnail::show(const QImage &i, quint64 of)
{
    patience.stop();
    const bool wasReady = isReady();
    shown = of;
    subject = next;
    if (i.cacheKey() == picture.cacheKey()) return;
    picture = i;
    isNew = true;
    update();
    if (wasReady != isReady()) emit readyChanged();
}
void SlideThumbnail::drop()
{
    patience.stop();
    if (picture.isNull() || (wanted && shown == wanted)) return;
    picture = {};
    shown = 0;
    isNew = true;
    update();
    emit readyChanged();
}

// MARK: In the scene
namespace {
struct CardMaterial : QSGMaterial {
    std::unique_ptr<QSGTexture> texture;
    QSizeF size;
    float radius = 0;
    /// Its shader wants to know places in the card, not in the window.
    CardMaterial() { setFlag(Blending); setFlag(NoBatching); }
    QSGMaterialType *type() const override { static QSGMaterialType t; return &t; }
    QSGMaterialShader *createShader(QSGRendererInterface::RenderMode) const override;
    // Each has a picture of its own.
    int compare(const QSGMaterial *o) const override { return this == o ? 0 : this < o ? -1 : 1; }
};
struct CardShader : QSGMaterialShader {
    CardShader() { setShaderFileName(VertexStage, QStringLiteral(":/amvon/render/thumbnail.vert.qsb")); setShaderFileName(FragmentStage, QStringLiteral(":/amvon/render/thumbnail.frag.qsb")); }
    bool updateUniformData(RenderState &state, QSGMaterial *now, QSGMaterial *) override
    {
        const auto *m = static_cast<CardMaterial *>(now);
        char *to = state.uniformData()->data();
        const QMatrix4x4 matrix = state.combinedMatrix();
        std::memcpy(to, matrix.constData(), 64);
        const float card[4]{float(m->size.width()), float(m->size.height()), qMin(m->radius, float(qMin(m->size.width(), m->size.height()) / 2)), float(state.devicePixelRatio())}, opacity = state.opacity();
        std::memcpy(to + 64, card, 16);
        std::memcpy(to + 80, &opacity, 4);
        return true;
    }
    void updateSampledImage(RenderState &state, int binding, QSGTexture **t, QSGMaterial *now, QSGMaterial *) override
    {
        if (binding != 1) return;
        *t = static_cast<CardMaterial *>(now)->texture.get();
        (*t)->commitTextureOperations(state.rhi(), state.resourceUpdateBatch());
    }
};
QSGMaterialShader *CardMaterial::createShader(QSGRendererInterface::RenderMode) const { return new CardShader; }
struct CardNode : QSGGeometryNode {
    CardMaterial material;
    QSGGeometry shape{QSGGeometry::defaultAttributes_TexturedPoint2D(), 4};
    CardNode() { shape.setDrawingMode(QSGGeometry::DrawTriangleStrip); setGeometry(&shape); setMaterial(&material); }
};
}
QSGNode *SlideThumbnail::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    auto *n = static_cast<CardNode *>(old);
    if (picture.isNull() || width() <= 0 || height() <= 0) { delete n; return nullptr; }
    const bool isFirst = !n;
    if (!n) n = new CardNode;
    if (isNew || isFirst) {
        n->material.texture.reset(window()->createTextureFromImage(picture));
        if (!n->material.texture) { delete n; return nullptr; }
        n->material.texture->setFiltering(QSGTexture::Linear);
        n->markDirty(QSGNode::DirtyMaterial);
        isNew = false;
    }
    if (isFirst || n->material.size != size()) {
        QSGGeometry::updateTexturedRectGeometry(&n->shape, boundingRect(), {0, 0, 1, 1});
        n->markDirty(QSGNode::DirtyGeometry);
    }
    if (n->material.size != size() || n->material.radius != float(round)) { n->material.size = size(); n->material.radius = float(round); n->markDirty(QSGNode::DirtyMaterial); }
    return n;
}

} // namespace amvon
