#include "OutputNodes.h"
#include "Core/DayTime.h"
#include <QQuickWindow>
#include <QSGOpacityNode>
#include <QSGRectangleNode>
#include <QSGTexture>
#include <QSGTransformNode>
#include <QScreen>
#include <QVector3D>
#include <QVector4D>
#include <private/qquickshadereffectsource_p.h>
#include <cstring>

namespace amvon {

// MARK: Clock
Stagehand *Stagehand::of(QQuickWindow *w)
{
    if (!w) return nullptr;
    if (auto *s = w->findChild<Stagehand *>(Qt::FindDirectChildrenOnly)) return s;
    return new Stagehand(w);
}
Stagehand::Stagehand(QQuickWindow *w) : QObject(w), window(w)
{
    measure();
    connect(w, &QWindow::screenChanged, this, [this] { measure(); });
    // Before a frame is drawn, on the thread that draws it.
    connect(w, &QQuickWindow::beforeRendering, this, [w, s = s] {
        s->isMoving = false;
        if (s->movers.isEmpty()) return;
        const double now = s->next();
        bool again = false;
        for (auto *m : std::as_const(s->movers)) again = m->move(now) || again;
        s->isMoving = again;
        if (again) w->update(); // from here this draws again without waiting for the main thread
    }, Qt::DirectConnection);
}
void Stagehand::measure()
{
    const auto *screen = window->screen();
    const double rate = screen ? screen->refreshRate() : 60;
    s->period = 1 / (rate >= 10 && rate < 1000 ? rate : 60);
}
/// The moment the frame will be seen, as far as it can be told: whole steps of the screen, so that a movement is even although frames begin a little early or late.
double Stagehand::Shared::next()
{
    if (const double t = fixed; t >= 0) return last = t;
    const double now = steadySeconds(), step = period;
    if (last <= 0 || now < last - 4 * step || now > last + 4 * step) return last = now;
    last += qMax(1.0, std::round((now - last) / step)) * step;
    last += (now - last) * 0.05;
    return last;
}

// MARK: Picture
struct PictureNode::Material : QSGMaterial {
    QSGTexture *texture = nullptr;
    float opacity = 1;
    QVector4D ramps[4]{{0, 0, 1, 0}, {0, 0, 1, 0}, {0, 0, 1, 0}, {0, 0, 1, 0}};
    bool isOpaque = false;
    QSGMaterialType *type() const override { static QSGMaterialType t; return &t; }
    QSGMaterialShader *createShader(QSGRendererInterface::RenderMode) const override;
    // Never drawn together with others: each has a texture and numbers of its own.
    int compare(const QSGMaterial *o) const override { return this == o ? 0 : this < o ? -1 : 1; }
};
namespace {
struct PictureShader : QSGMaterialShader {
    PictureShader()
    {
        setShaderFileName(VertexStage, QStringLiteral(":/amvon/render/picture.vert.qsb"));
        setShaderFileName(FragmentStage, QStringLiteral(":/amvon/render/picture.frag.qsb"));
    }
    bool updateUniformData(RenderState &state, QSGMaterial *now, QSGMaterial *) override
    {
        const auto *m = static_cast<PictureNode::Material *>(now);
        char *to = state.uniformData()->data();
        if (state.isMatrixDirty()) { const QMatrix4x4 x = state.combinedMatrix(); std::memcpy(to, x.constData(), 64); }
        for (int i = 0; i < 4; ++i) { const float v[4]{m->ramps[i].x(), m->ramps[i].y(), m->ramps[i].z(), 0}; std::memcpy(to + 64 + i * 16, v, 16); }
        const float o = m->opacity * state.opacity();
        std::memcpy(to + 128, &o, 4);
        return true;
    }
    void updateSampledImage(RenderState &state, int binding, QSGTexture **t, QSGMaterial *now, QSGMaterial *) override
    {
        if (binding != 1) return;
        auto *m = static_cast<PictureNode::Material *>(now);
        if (!m->texture) return;
        m->texture->setFiltering(QSGTexture::Linear);
        m->texture->setHorizontalWrapMode(QSGTexture::ClampToEdge); m->texture->setVerticalWrapMode(QSGTexture::ClampToEdge);
        m->texture->commitTextureOperations(state.rhi(), state.resourceUpdateBatch());
        *t = m->texture;
    }
};
}
QSGMaterialShader *PictureNode::Material::createShader(QSGRendererInterface::RenderMode) const { return new PictureShader; }

PictureNode::PictureNode() : material(new Material), shape(QSGGeometry::defaultAttributes_TexturedPoint2D(), 4)
{
    material->setFlag(QSGMaterial::Blending);
    shape.setDrawingMode(QSGGeometry::DrawTriangleStrip);
    QSGGeometry::updateTexturedRectGeometry(&shape, {}, {});
    setGeometry(&shape);
    setMaterial(material);
    setFlag(OwnsMaterial);
}
void PictureNode::setTexture(QSGTexture *t, bool isOpaque)
{
    if (t == material->texture && isOpaque == material->isOpaque) return;
    material->texture = t; material->isOpaque = isOpaque;
    material->setFlag(QSGMaterial::Blending, !isOpaque || material->opacity < 1);
    setPlace(rect, source);
    markDirty(DirtyMaterial);
}
void PictureNode::setPlace(const QRectF &r, const QRectF &s)
{
    const QRectF place = material->texture && material->opacity > 0 ? r : QRectF();
    const QSGGeometry::TexturedPoint2D *v = shape.vertexDataAsTexturedPoint2D();
    const bool same = s == source && v[0].x == float(place.left()) && v[0].y == float(place.top()) && v[3].x == float(place.right()) && v[3].y == float(place.bottom());
    rect = r; source = s;
    if (same) return;
    QSGGeometry::updateTexturedRectGeometry(&shape, place, s);
    markDirty(DirtyGeometry);
}
void PictureNode::setOpacity(double v)
{
    if (float(v) == material->opacity) return;
    material->opacity = float(v);
    material->setFlag(QSGMaterial::Blending, !material->isOpaque || v < 1);
    setPlace(rect, source);
    markDirty(DirtyMaterial);
}
void PictureNode::setRamp(int i, const QVector3D &v)
{
    const QVector4D x(v, 0);
    if (material->ramps[i] == x) return;
    material->ramps[i] = x;
    if (x != QVector4D(0, 0, 1, 0)) { material->isOpaque = false; material->setFlag(QSGMaterial::Blending); }
    markDirty(DirtyMaterial);
}
void PictureNode::setRamp(int i, const Ramp &r, double left, double scale)
{
    // From its own units to those of the node.
    if (r.isNothing()) setRamp(i, QVector3D(0, 0, 1));
    else setRamp(i, QVector3D(float(r.b / scale), 0, float(r.a - r.b * left / scale)));
}
void PictureNode::preprocess() { if (auto *t = qobject_cast<QSGDynamicTexture *>(material->texture)) if (t->updateTexture()) markDirty(DirtyMaterial); }

// MARK: Layer
/// Decides the opacity of its item for every frame. The item itself keeps one that is neither 0 nor 1, so that it always has a node for it, and never shows it.
struct MovingItem::Node : QSGNode, Mover {
    std::shared_ptr<Stagehand::Shared> clock;
    std::shared_ptr<Progress> progress;
    QSGTransformNode *item = nullptr;
    PictureNode *picture = nullptr;
    Move motion;
    QSizeF size;
    ~Node() override { if (clock) clock->remove(this); }
    bool move(double now) override
    {
        const auto s = motion.at(now, size, size);
        QMatrix4x4 m;
        if (s.rect.topLeft() != QPointF() || s.rect.size() != size) { m.translate(float(s.rect.x()), float(s.rect.y())); const double k = s.rect.width() / size.width(); m.scale(float(k), float(k)); }
        if (item->matrix() != m) item->setMatrix(m);
        if (auto *o = item->firstChild(); o && o->type() == QSGNode::OpacityNodeType) { auto *n = static_cast<QSGOpacityNode *>(o); if (n->opacity() != s.opacity) n->setOpacity(s.opacity); }
        if (picture) { picture->setRamp(0, s.ramps[0]); picture->setRamp(1, s.ramps[1]); }
        if (!s.isMoving) progress->done = motion.out ? motion.out->number : motion.in ? motion.in->number : 0;
        return s.isMoving;
    }
};

MovingItem::MovingItem(QQuickItem *parent) : QQuickItem(parent), content(new QQuickItem(this))
{
    setFlag(ItemHasContents);
    setOpacity(0.5);
}
MovingItem::~MovingItem() { if (layer) layer->setSourceItem(nullptr); }
void MovingItem::arrive(const Transition &t) { in = Motion::arriving(t); setLayered(in->wipes() || (in->fades() && isStacked())); update(); }
void MovingItem::leave(const Transition &t, bool keepsSolid) { out = Motion::leaving(t, 0, keepsSolid); setLayered(layer || out->wipes() || (out->fades() && isStacked())); update(); }
bool MovingItem::isDone() const { const auto &m = out ? out : in; return !m || progress->done == m->number; }
void MovingItem::rest() { if (out) return; in.reset(); setLayered(false); update(); }
void MovingItem::setPictureSize(const QSizeF &s)
{
    setSize(s); content->setSize(s);
    if (layer) { setLayered(false); setLayered(true); }
    update();
}
void MovingItem::setLayered(bool v)
{
    if (v == (layer != nullptr)) return;
    if (!v) { layer->setSourceItem(nullptr); layer->setParentItem(nullptr); layer->deleteLater(); layer = nullptr; return; }
    layer = new QQuickShaderEffectSource(this);
    layer->setVisible(false);
    layer->setSize(size());
    const double ratio = window() ? window()->effectiveDevicePixelRatio() : 1;
    layer->setTextureSize(QSize(qRound(width() * ratio), qRound(height() * ratio)));
    layer->setHideSource(true);
    layer->setSourceItem(content);
}
void MovingItem::itemChange(ItemChange c, const ItemChangeData &v)
{
    if (c == ItemSceneChange && v.window) Stagehand::of(v.window);
    QQuickItem::itemChange(c, v);
}
QSGNode *MovingItem::updatePaintNode(QSGNode *old, UpdatePaintNodeData *data)
{
    auto *n = static_cast<Node *>(old);
    if (!n) { n = new Node; n->clock = Stagehand::of(window())->shared(); n->clock->add(n); n->progress = progress; }
    n->item = data->transformNode;
    n->motion.take(in, out);
    n->size = QSizeF(qMax(1.0, width()), qMax(1.0, height()));
    if (layer) {
        if (!n->picture) { n->picture = new PictureNode; n->picture->setFlag(QSGNode::OwnedByParent); n->picture->setChanging(true); n->appendChildNode(n->picture); }
        n->picture->setTexture(layer->textureProvider()->texture());
        n->picture->setPlace(QRectF({0, 0}, n->size));
    } else if (n->picture) { n->removeChildNode(n->picture); delete n->picture; n->picture = nullptr; }
    return n;
}

// MARK: Slide
struct SlideItem::Node : QSGNode, Mover {
    using Part = SlidePicture::Part;
    struct Texture { qint64 key = 0; std::unique_ptr<QSGTexture> texture; };
    struct Shown {
        Part part;
        Move motion;
        std::vector<Texture> textures;
        QList<PictureNode *> nodes;          ///< one for each picture, times the copies of scrolling text
        QSGNode *holder = nullptr;           ///< carries the turn of scrolling text
        TickerMotion ticker;
        double begin = -1;
        bool isStill = false;                ///< settled: nothing to do until something is handed over
    };
    std::shared_ptr<Stagehand::Shared> clock;
    std::vector<std::unique_ptr<Shown>> parts;
    QSGRectangleNode *back[4]{};
    QSizeF canvas;
    double scale = 1;       ///< points per canvas unit
    QPointF origin;
    QRectF edge;            ///< the canvas in points, on whole pixels
    ~Node() override { if (clock) clock->remove(this); }

    QRectF onItem(const QRectF &r) const { return {origin.x() + r.x() * scale, origin.y() + r.y() * scale, r.width() * scale, r.height() * scale}; }
    /// Shows what lies inside `limit`; `r` in points.
    static void put(PictureNode *n, const QRectF &r, const QRectF &limit)
    {
        const QRectF seen = r & limit;
        if (seen.isEmpty() || r.isEmpty()) { n->setPlace({}, {0, 0, 1, 1}); return; }
        n->setPlace(seen, seen == r ? QRectF(0, 0, 1, 1) : QRectF((seen.x() - r.x()) / r.width(), (seen.y() - r.y()) / r.height(), seen.width() / r.width(), seen.height() / r.height()));
    }
    bool move(double now) override
    {
        bool again = false;
        for (const auto &p : parts) if (!p->isStill) { p->isStill = !(p->part.scrolls ? scroll(*p, now) : place(*p, now)); again = again || !p->isStill; }
        return again;
    }
    bool place(Shown &s, double now)
    {
        const QRectF own = onItem(s.part.region);
        auto at = s.motion.at(now, own.size(), QSizeF(canvas.width() * scale, canvas.height() * scale));
        const bool shown = s.part.isShown && (s.part.isBuilt || s.part.out);
        for (qsizetype i = 0; i < s.nodes.size() && i < s.part.pictures.size(); ++i) {
            // The picture lies a little beside its region, on whole pixels.
            const QRectF f = onItem(s.part.pictures[i].frame).translated(-own.topLeft());
            const double k = own.width() > 0 ? at.rect.width() / own.width() : 1;
            auto *n = s.nodes[i];
            n->setOpacity(shown ? at.opacity : 0);
            put(n, QRectF(own.x() + at.rect.x() + f.x() * k, own.y() + at.rect.y() + f.y() * k, f.width() * k, f.height() * k), edge);
            for (int r = 0; r < 2; ++r) n->setRamp(r, at.ramps[r], own.x() + at.rect.x(), k);
        }
        return at.isMoving;
    }
    bool scroll(Shown &s, double now)
    {
        const auto &p = s.part;
        const bool flat = isHorizontal(p.scroller);
        const QRectF box = onItem(p.region);
        auto at = s.motion.at(now, box.size(), QSizeF(canvas.width() * scale, canvas.height() * scale));
        if (s.begin < 0) s.begin = now;
        const double t = now - s.begin, offset = s.ticker.offset(t);
        const bool shown = p.isShown && (p.isBuilt || p.out);
        // Everything in the units of the canvas, from the corner of the box; the box itself may be on its way in or out.
        const QRectF frame(box.topLeft() + at.rect.topLeft(), at.rect.size());
        const double k = p.region.width() > 0 ? frame.width() / p.region.width() : scale;
        const QRectF limit = s.holder ? frame : frame & edge;
        const auto count = p.pictures.size();
        for (qsizetype i = 0; i < s.nodes.size() && count; ++i) {
            const auto &picture = p.pictures[i % count];
            const double shift = double(i / count) * s.ticker.period + offset;
            QPointF o = picture.frame.topLeft();
            switch (p.scroller.direction) {
            case ProScroller::Direction::Left: o.rx() += shift; break;
            case ProScroller::Direction::Right: o.rx() += p.region.width() - p.strip.width() - shift; break;
            case ProScroller::Direction::Up: o.ry() += shift; break;
            case ProScroller::Direction::Down: o.ry() += p.region.height() - p.strip.height() - shift; break;
            }
            auto *n = s.nodes[i];
            n->setOpacity(shown ? at.opacity * p.opacity : 0);
            put(n, QRectF(frame.topLeft() + o * k, picture.frame.size() * k), limit);
            for (int r = 0; r < 2; ++r) n->setRamp(r, at.ramps[r], frame.x(), at.rect.width() / qMax(box.width(), 1e-6));
            // Soft ends of the box.
            const double length = flat ? frame.width() : frame.height(), from = flat ? frame.left() : frame.top();
            const auto fade = [&](int index, double part, double sign, double zero) {
                if (part <= 0 || length <= 0) { n->setRamp(index, QVector3D(0, 0, 1)); return; }
                const double b = sign / (part * length);
                n->setRamp(index, flat ? QVector3D(float(b), 0, float(-b * zero)) : QVector3D(0, float(b), float(-b * zero)));
            };
            fade(2, qMin(p.scroller.fadeStart, 0.5), 1, from);
            fade(3, qMin(p.scroller.fadeEnd, 0.5), -1, from + length);
        }
        return at.isMoving || (shown && s.ticker.isMoving(t));
    }
    void drop(Shown &s) { if (s.holder) { removeChildNode(s.holder); delete s.holder; } else for (auto *n : std::as_const(s.nodes)) { removeChildNode(n); delete n; } }
    void take(const SlidePicture &p, QQuickWindow *w)
    {
        // Parts are matched by their place in the list; textures by the picture they were made of.
        std::vector<Texture> spare;
        const auto texture = [&](std::vector<Texture> &own, const QImage &image) -> QSGTexture * {
            const auto key = image.cacheKey();
            for (auto &t : own) if (t.key == key) return t.texture.get();
            for (auto &t : spare) if (t.key == key && t.texture) { own.push_back(std::move(t)); return own.back().texture.get(); }
            own.push_back({key, std::unique_ptr<QSGTexture>(w->createTextureFromImage(image, image.hasAlphaChannel() ? QQuickWindow::TextureHasAlphaChannel : QQuickWindow::TextureIsOpaque))});
            return own.back().texture.get();
        };
        auto before = std::move(parts);
        parts.clear();
        QList<QSGNode *> order;
        for (auto &b : before) for (auto &t : b->textures) spare.push_back(std::move(t));
        for (qsizetype i = 0; i < p.parts.size(); ++i) {
            auto s = std::make_unique<Shown>();
            const auto &part = p.parts[i];
            if (size_t(i) < before.size()) { s->motion = before[size_t(i)]->motion; if (before[size_t(i)]->part.run == part.run) s->begin = before[size_t(i)]->begin; }
            s->part = part;
            s->motion.take(part.in, part.out);
            if (part.scrolls) {
                const bool flat = isHorizontal(part.scroller);
                const double unit = flat ? p.canvas.width() / 1920 * 400 : p.canvas.height() / 1080 * 200;
                s->ticker = TickerMotion(part.scroller, flat ? part.region.width() : part.region.height(), flat ? part.strip.width() : part.strip.height(), qBound(0.01, part.scroller.rate, 4.0) * unit);
                if (part.turn != 0) {
                    auto *turn = new QSGTransformNode;
                    const QPointF c = onItem(part.region).center();
                    QMatrix4x4 m; m.translate(float(c.x()), float(c.y())); m.rotate(float(part.turn), 0, 0, 1); m.translate(float(-c.x()), float(-c.y()));
                    turn->setMatrix(m);
                    s->holder = turn;
                    appendChildNode(turn);
                }
            }
            for (int c = 0; c < s->ticker.copies; ++c)
                for (const auto &picture : part.pictures) {
                    auto *n = new PictureNode;
                    if (!picture.isEmpty()) n->setTexture(texture(s->textures, picture.image), !picture.image.hasAlphaChannel());
                    (s->holder ? s->holder : this)->appendChildNode(n);
                    s->nodes.append(n);
                }
            parts.push_back(std::move(s));
        }
        for (auto &b : before) drop(*b);
    }
    void ground(const SlidePicture &p, const QSizeF &size, QQuickWindow *w)
    {
        // Colour around the canvas only, where the picture has it already: nothing is painted twice, so it can fade.
        const QRectF all({0, 0}, size);
        QRectF rects[4]{};
        if (p.background && !p.isPainted) rects[0] = all;
        else if (p.background) {
            const QRectF in = !p.parts.isEmpty() && !p.parts.first().pictures.isEmpty() ? onItem(p.parts.first().pictures.first().frame) & all : edge;
            rects[0] = QRectF(0, 0, all.width(), in.top()); rects[1] = QRectF(0, in.bottom(), all.width(), all.height() - in.bottom());
            rects[2] = QRectF(0, in.top(), in.left(), in.height()); rects[3] = QRectF(in.right(), in.top(), all.width() - in.right(), in.height());
        }
        for (int i = 0; i < 4; ++i) {
            const bool on = rects[i].width() > 0.01 && rects[i].height() > 0.01;
            if (!on) { if (back[i]) { removeChildNode(back[i]); delete back[i]; back[i] = nullptr; } continue; }
            if (!back[i]) back[i] = w->createRectangleNode();
            else removeChildNode(back[i]);
            back[i]->setRect(rects[i]); back[i]->setColor(*p.background);
            prependChildNode(back[i]);
        }
    }
};

SlideItem::SlideItem(QQuickItem *parent) : QQuickItem(parent) { setFlag(ItemHasContents); }
void SlideItem::setPicture(const SlidePicture &p)
{
    now = p;
    const double t = steadySeconds();
    for (const auto &x : p.parts) for (const auto &m : {x.in, x.out}) if (m) movesUntil = qMax(movesUntil, t + m->total() + 0.1);
    update();
}
bool SlideItem::isMoving() const
{
    if (steadySeconds() < movesUntil) return true;
    for (const auto &p : now.parts) if (p.scrolls && p.isShown && p.isBuilt && p.scroller.isEnabled) return true;
    return false;
}
void SlideItem::itemChange(ItemChange c, const ItemChangeData &v)
{
    if (c == ItemSceneChange && v.window) Stagehand::of(v.window);
    if (c == ItemDevicePixelRatioHasChanged) update();
    QQuickItem::itemChange(c, v);
}
void SlideItem::geometryChange(const QRectF &n, const QRectF &b) { QQuickItem::geometryChange(n, b); update(); }
QSGNode *SlideItem::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    auto *n = static_cast<Node *>(old);
    if (!n) { n = new Node; n->clock = Stagehand::of(window())->shared(); n->clock->add(n); }
    const double ratio = window()->effectiveDevicePixelRatio();
    const auto snap = [&](double v) { return std::round(v * ratio) / ratio; };
    n->canvas = now.canvas;
    n->scale = SlideItem::pixelScale(now.canvas, size(), 1);
    n->origin = QPointF(snap((width() - now.canvas.width() * n->scale) / 2), snap((height() - now.canvas.height() * n->scale) / 2));
    n->edge = QRectF(n->origin, QSizeF(std::ceil(now.canvas.width() * n->scale * ratio - 0.001) / ratio, std::ceil(now.canvas.height() * n->scale * ratio - 0.001) / ratio));
    n->take(now, window());
    n->ground(now, size(), window());
    return n;
}

// MARK: Plain
PictureItem::PictureItem(QQuickItem *parent) : QQuickItem(parent) { setFlag(ItemHasContents); }
void PictureItem::setImage(const QImage &i) { if (i.cacheKey() == picture.cacheKey()) return; picture = i; update(); }
QSGNode *PictureItem::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    struct Node : PictureNode { std::unique_ptr<QSGTexture> texture; qint64 key = 0; };
    auto *n = static_cast<Node *>(old);
    if (picture.isNull() || width() <= 0 || height() <= 0) { delete n; return nullptr; }
    if (!n) n = new Node;
    if (n->key != picture.cacheKey()) {
        std::unique_ptr<QSGTexture> t(window()->createTextureFromImage(picture, picture.hasAlphaChannel() ? QQuickWindow::TextureHasAlphaChannel : QQuickWindow::TextureIsOpaque));
        n->setTexture(t.get(), !picture.hasAlphaChannel());
        n->texture = std::move(t); n->key = picture.cacheKey();
    }
    n->setPlace(boundingRect());
    return n;
}
ColorItem::ColorItem(QQuickItem *parent) : QQuickItem(parent) { setFlag(ItemHasContents); }
void ColorItem::setColor(const QColor &c) { if (c == fill) return; fill = c; update(); }
QSGNode *ColorItem::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    auto *n = static_cast<QSGRectangleNode *>(old);
    if (fill.alpha() == 0 || width() <= 0 || height() <= 0) { delete n; return nullptr; }
    if (!n) n = window()->createRectangleNode();
    n->setRect(boundingRect()); n->setColor(fill);
    return n;
}

} // namespace amvon
