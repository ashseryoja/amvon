#pragma once
#include "Undo.h"
#include <QQuickItem>
#include <qqmlregistration.h>

namespace amvon {

/// Ctrl+Z in a window with an undo of its own takes back what was changed in that window, never anything of the open song: `WindowUndo { undo: Setup.undo }` anywhere in it. It counts while it is visible.
class WindowUndo : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(amvon::UndoHub *undo MEMBER hub)
public:
    explicit WindowUndo(QQuickItem *parent = nullptr) : QQuickItem(parent) { all.append(this); }
    ~WindowUndo() override { all.removeAll(this); }
    /// The one of the window in front.
    static UndoHub *inFront();
    /// The window in front; tests say which one that is.
    static std::function<QWindow *()> front;
private:
    static QList<WindowUndo *> all;
    QPointer<UndoHub> hub;
};

} // namespace amvon
