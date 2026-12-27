#include "OutputSurface.h"
#include "Render/OutputNodes.h"
#include "Render/OutputView.h"
#include "Render/SlideParts.h"
#include <QQuickWindow>
#include <QSGMaterial>
#include <QSGTexture>
#include <cmath>
#include <cstring>
#include <private/qquickshadereffectsource_p.h>
#include <private/qsgadaptationlayer_p.h>
#include <rhi/qrhi.h>
#include <vector>

namespace amvon {

using geometry::Correction;

namespace {
/// A picture kept by hand: one place of the ring for delayed outputs.
struct KeptTexture : QSGTexture {
    std::unique_ptr<QRhiTexture> texture;
    qint64 comparisonKey() const override { return qint64(quintptr(texture.get())); }
    QRhiTexture *rhiTexture() const override { return texture.get(); }
    QSize textureSize() const override { return texture ? texture->pixelSize() : QSize(); }
    bool hasAlphaChannel() const override { return true; }
    bool hasMipmaps() const override { return false; }
};
struct Finishing : QSGMaterial {
    QSGLayer *source = nullptr;
    Correction correction;
    bool isBent = false;
    // Delay
    geometry::DelayLine line;
    std::vector<std::unique_ptr<KeptTexture>> ring;
    bool isNew = false;
    std::optional<int> show;
    Finishing() { setFlag(Blending); setFlag(RequiresFullMatrix); setFlag(NoBatching); }
    QSGMaterialType *type() const override { static QSGMaterialType t; return &t; }
    QSGMaterialShader *createShader(QSGRendererInterface::RenderMode) const override;
    int compare(const QSGMaterial *o) const override { return this == o ? 0 : this < o ? -1 : 1; }
};
struct FinishingShader : QSGMaterialShader {
    FinishingShader()
    {
        setShaderFileName(VertexStage, QStringLiteral(":/amvon/screens/output.vert.qsb"));
        setShaderFileName(FragmentStage, QStringLiteral(":/amvon/screens/output.frag.qsb"));
    }
    bool updateUniformData(RenderState &state, QSGMaterial *now, QSGMaterial *) override
    {
        const auto *m = static_cast<Finishing *>(now);
        const auto &c = m->correction;
        char *to = state.uniformData()->data();
        const QMatrix4x4 x = state.combinedMatrix();
        std::memcpy(to, x.constData(), 64);
        const bool isEmpty = m->line.delay > 0 && !m->show;
        const float v[12]{float(c.gain[0]), float(c.gain[1]), float(c.gain[2]), float(c.lift), float(c.left), float(c.right), float(c.power), c.isKey ? 1.f : 0.f, isEmpty ? 0.f : state.opacity(), c.changesColour() ? 1.f : 0.f, m->isBent ? 1.f : 0.f, 0};
        std::memcpy(to + 64, v, sizeof v);
        return true;
    }
    void updateSampledImage(RenderState &state, int binding, QSGTexture **t, QSGMaterial *now, QSGMaterial *) override
    {
        if (binding != 1) return;
        auto *m = static_cast<Finishing *>(now);
        if (!m->source) return;
        QSGTexture *from = m->source;
        from->setFiltering(QSGTexture::Linear); from->setHorizontalWrapMode(QSGTexture::ClampToEdge); from->setVerticalWrapMode(QSGTexture::ClampToEdge);
        from->commitTextureOperations(state.rhi(), state.resourceUpdateBatch());
        if (auto *r = from->rhiTexture(); r && m->line.delay > 0) {
            if (m->isNew) {
                m->isNew = false;
                if (m->ring.empty() || m->ring[0]->textureSize() != r->pixelSize() || int(m->ring.size()) != m->line.places()) {
                    m->ring.clear(); m->line = geometry::DelayLine(m->line.delay);
                    for (int i = 0; i < m->line.places(); ++i) {
                        auto k = std::make_unique<KeptTexture>();
                        k->texture.reset(state.rhi()->newTexture(r->format(), r->pixelSize()));
                        if (!k->texture->create()) { m->ring.clear(); break; }
                        k->setFiltering(QSGTexture::Linear); k->setHorizontalWrapMode(QSGTexture::ClampToEdge); k->setVerticalWrapMode(QSGTexture::ClampToEdge);
                        m->ring.push_back(std::move(k));
                    }
                }
                m->show.reset();
                if (!m->ring.empty()) {
                    const auto step = m->line.next();
                    state.resourceUpdateBatch()->copyTexture(m->ring[size_t(step.write)]->texture.get(), r);
                    m->show = step.show;
                }
            }
            if (m->show) { *t = m->ring[size_t(*m->show)].get(); return; }
        }
        *t = from;
    }
};
QSGMaterialShader *Finishing::createShader(QSGRendererInterface::RenderMode) const { return new FinishingShader; }

const QSGGeometry::AttributeSet &bentVertices()
{
    static const QSGGeometry::Attribute a[]{QSGGeometry::Attribute::createWithAttributeType(0, 2, QSGGeometry::FloatType, QSGGeometry::PositionAttribute), QSGGeometry::Attribute::createWithAttributeType(1, 3, QSGGeometry::FloatType, QSGGeometry::TexCoordAttribute)};
    static const QSGGeometry::AttributeSet s{2, 5 * sizeof(float), a};
    return s;
}
struct FinishNode : QSGGeometryNode, Mover {
    std::shared_ptr<Stagehand::Shared> clock;
    Finishing *material = new Finishing;
    QSGGeometry shape{bentVertices(), 4};
    FinishNode()
    {
        shape.setDrawingMode(QSGGeometry::DrawTriangleStrip);
        std::memset(shape.vertexData(), 0, size_t(shape.vertexCount() * shape.sizeOfVertex()));
        setGeometry(&shape); setMaterial(material); setFlag(OwnsMaterial); setFlag(UsePreprocess);
    }
    ~FinishNode() override { if (clock) clock->remove(this); }
    /// A delayed output goes on until the last frame has come through, so it is drawn at every refresh.
    bool move(double) override { return material->line.delay > 0; }
    /// The picture is made anew for every frame of the window: something in it has changed, or there would be no frame.
    void preprocess() override
    {
        if (!material->source) return;
        material->source->markDirtyTexture();
        material->source->updateTexture();
        material->isNew = true;
        markDirty(DirtyMaterial);
    }
    void place(const QTransform &pin, const QSizeF &s)
    {
        auto *v = static_cast<float *>(shape.vertexData());
        const QPointF at[4]{{0, 0}, {0, 1}, {1, 0}, {1, 1}};
        for (int i = 0; i < 4; ++i) {
            const double x = at[i].x() * s.width(), y = at[i].y() * s.height();
            const QPointF p = pin.map(QPointF(x, y));
            *v++ = float(p.x()); *v++ = float(p.y()); *v++ = float(at[i].x()); *v++ = float(at[i].y()); *v++ = float(pin.m13() * x + pin.m23() * y + pin.m33());
        }
        markDirty(DirtyGeometry);
    }
};
}

/// Takes the finished picture of an item and puts it on the output: bent, corrected, later.
class FinishItem : public QQuickItem {
public:
    FinishItem(QQuickItem *source, QQuickItem *parent) : QQuickItem(parent), layer(new QQuickShaderEffectSource(this))
    {
        setFlag(ItemHasContents);
        layer->setVisible(false); layer->setHideSource(true); layer->setSourceItem(source);
    }
    ~FinishItem() override { layer->setSourceItem(nullptr); }
    void set(const Correction &c, const QTransform &p, int d, const QSizeF &s)
    {
        const double ratio = window() ? window()->effectiveDevicePixelRatio() : 1;
        correction = c; pin = p; delay = d;
        setSize(s);
        layer->setSize(s);
        layer->setTextureSize(QSize(qMax(1, qRound(s.width() * ratio)), qMax(1, qRound(s.height() * ratio))));
        update();
    }
    int delay = 0;
protected:
    void itemChange(ItemChange c, const ItemChangeData &v) override { if (c == ItemSceneChange && v.window) Stagehand::of(v.window); QQuickItem::itemChange(c, v); }
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override
    {
        auto *n = static_cast<FinishNode *>(old);
        if (!n) { n = new FinishNode; n->clock = Stagehand::of(window())->shared(); n->clock->add(n); }
        auto *m = n->material;
        m->source = qobject_cast<QSGLayer *>(layer->textureProvider()->texture());
        m->correction = correction; m->isBent = !pin.isIdentity();
        if (m->line.delay != delay) { m->line = geometry::DelayLine(delay); m->ring.clear(); m->show.reset(); }
        n->place(pin, size());
        n->markDirty(QSGNode::DirtyMaterial);
        return n;
    }
private:
    QQuickShaderEffectSource *layer;
    Correction correction;
    QTransform pin;
};

OutputSurface::OutputSurface(const OutputPlan::Item &i, QQuickItem *parent) : QQuickItem(parent), now(i), ground(new ColorItem(this)), crop(new QQuickItem(this)), behind(new ColorItem(crop)), view(new OutputView(crop)), test(new PictureItem(crop))
{
    crop->setClip(true);
    test->setVisible(false);
    if (parent) setSize(parent->size());
    view->setScreen(now.key.screen);
    arrange();
}
OutputSurface::~OutputSurface() { delete finish; }
void OutputSurface::setItem(const OutputPlan::Item &i)
{
    if (i == now) return;
    now = i;
    view->setScreen(now.key.screen);
    arrange();
    drawPattern(false);
}
void OutputSurface::setPattern(std::optional<TestPattern> p, bool at)
{
    if (p == shown && !(at && !drawn)) return;
    shown = p;
    drawPattern(at);
}
void OutputSurface::drawPattern(bool at)
{
    if (!shown) { test->setVisible(false); test->setImage({}); drawn.reset(); return; }
    const Drawn wanted{*shown, now.size, now.title};
    if (drawn == wanted) return;
    drawn = wanted;
    renderqueue::run(QList<std::function<Picture()>>{[wanted] { return Picture{amvon::picture(wanted.p, wanted.size, wanted.title), QRectF(0, 0, 1, 1)}; }}, at, this, [this, wanted](const QList<Picture> &p) {
        if (drawn != wanted) return;
        test->setImage(p.first().image);
        test->setVisible(true);
    });
}
void OutputSurface::refresh(bool animated) { view->refresh(animated); }
bool OutputSurface::isMoving() const { return !shown && view->isMoving(); }
void OutputSurface::geometryChange(const QRectF &n, const QRectF &b) { QQuickItem::geometryChange(n, b); if (n.size() != b.size()) arrange(); }
void OutputSurface::itemChange(ItemChange c, const ItemChangeData &v) { QQuickItem::itemChange(c, v); if (c == ItemDevicePixelRatioHasChanged || (c == ItemSceneChange && v.window)) arrange(); }
void OutputSurface::arrange()
{
    if (width() < 1 || height() < 1) return;
    const auto &t = now.target;
    const double ratio = window() ? window()->effectiveDevicePixelRatio() : 1;
    const auto snap = [ratio](double v) { return std::round(v * ratio) / ratio; };
    QRectF box = geometry::fit(now.aspect(), size());
    box = QRectF(QPointF(snap(box.left()), snap(box.top())), QPointF(snap(box.right()), snap(box.bottom())));
    if (box.isEmpty()) return;
    const bool isKey = t.alphaKey || isSeeThrough(t);
    ground->setSize(size()); ground->setColor(isSeeThrough(t) ? QColor(Qt::transparent) : QColor(Qt::black));
    crop->setPosition(box.topLeft()); crop->setSize(box.size());
    behind->setSize(box.size()); behind->setColor(isKey ? QColor(Qt::transparent) : QColor(Qt::black));
    // The whole screen is laid out behind the crop and moved so that this output's part shows.
    const QRectF r = now.region;
    const QSizeF full(box.width() / qMax(r.width(), 0.01), box.height() / qMax(r.height(), 0.01));
    const QPointF origin(-snap(r.x() * full.width()), -snap(r.y() * full.height()));
    view->setKey(isKey);
    view->setPosition(origin); view->setSize(full);
    test->setPosition(origin); test->setSize(full);
    // An offset of 0.1 moves a corner by a tenth of the picture.
    const QTransform pin = t.cornersEnabled ? geometry::cornerPin(t.corners, box.size()) : QTransform();
    const Correction c(t, now.blend);
    // Signals are held back by the thread that sends them, together with their sound.
    const int delay = now.place.kind == OutputPlan::Place::Kind::NDI ? 0 : qBound(0, t.delayFrames, 60);
    if (!pin.isIdentity() || !c.isNothing() || delay > 0) {
        if (!finish) finish = new FinishItem(crop, this);
        finish->setPosition(box.topLeft());
        finish->set(c, pin, delay, box.size());
    } else { delete finish; finish = nullptr; }
}

} // namespace amvon
