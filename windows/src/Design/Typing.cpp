#include "Typing.h"
#include <QMouseEvent>

namespace amvon {

void ClickAway::setItem(QQuickItem *i) { if (field == i) return; field = i; watch(); emit changed(); }
void ClickAway::setActive(bool on) { if (isActive == on) return; isActive = on; watch(); emit changed(); }
void ClickAway::watch()
{
    auto *now = isActive && field ? field->window() : nullptr;
    if (now == window) return;
    if (window) window->removeEventFilter(this);
    window = now;
    if (window) window->installEventFilter(this);
}
bool ClickAway::eventFilter(QObject *, QEvent *e)
{
    if (e->type() == QEvent::MouseButtonPress && field && !field->contains(field->mapFromScene(static_cast<QMouseEvent *>(e)->scenePosition()))) emit away();
    return false;
}

} // namespace amvon
