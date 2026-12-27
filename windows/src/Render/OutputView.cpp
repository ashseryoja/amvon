#include "OutputView.h"
#include "Items.h"

namespace amvon {

struct OutputView::Private { QUuid screen; SlideThumbnail *slide = nullptr; std::optional<LookSpec> look; std::optional<StageLayoutSpec> layout; bool isKey = false; };
OutputView::OutputView(QQuickItem *parent) : QQuickItem(parent), d(std::make_unique<Private>())
{
    d->slide = new SlideThumbnail(this);
    if (auto *c = AppContext::instance()) connect(c->live(), &LiveState::settled, this, [this] { refresh(true); });
}
OutputView::~OutputView() = default;
QUuid OutputView::screen() const { return d->screen; }
void OutputView::setScreen(const QUuid &id) { if (id == d->screen) return; d->screen = id; emit screenChanged(); refresh(); }
void OutputView::setLook(const std::optional<LookSpec> &l) { d->look = l; refresh(); }
void OutputView::setLayout(const std::optional<StageLayoutSpec> &l) { d->layout = l; refresh(); }
void OutputView::setKey(bool v) { d->isKey = v; refresh(); }
void OutputView::refresh(bool) { const auto s = AppContext::instance() ? AppContext::instance()->live()->slide() : std::nullopt; d->slide->setSlide(QVariant::fromValue(s ? s->slide : ProSlide())); d->slide->setVisible(s.has_value()); }
bool OutputView::isMoving() const { return false; }
void OutputView::geometryChange(const QRectF &now, const QRectF &before) { QQuickItem::geometryChange(now, before); d->slide->setSize(now.size()); }

} // namespace amvon
