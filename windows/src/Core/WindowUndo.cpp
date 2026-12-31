#include "WindowUndo.h"
#include <QGuiApplication>
#include <QPointer>
#include <QQuickWindow>

namespace amvon {

std::function<QWindow *()> WindowUndo::front = [] { return QGuiApplication::focusWindow(); };
QList<WindowUndo *> WindowUndo::all;

UndoHub *WindowUndo::inFront()
{
    const auto *w = front();
    for (const auto *u : std::as_const(all)) if (w && u->window() == w && u->isVisible() && u->hub) return u->hub;
    return nullptr;
}

} // namespace amvon
