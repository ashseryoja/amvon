#include "ShowKeys.h"
#include "LibraryModel.h"
#include "ShowModel.h"
#include <QKeyEvent>
#include <QQuickItem>
#include <QQuickWindow>

namespace amvon {

namespace pos { enum { A = 0, Z = 6, X = 7, C = 8, V = 9, Space = 49, Right = 124, Down = 125, PageDown = 121, Left = 123, Up = 126, PageUp = 116, Home = 115, Return = 36, Enter = 76, Escape = 53, Backspace = 51, Delete = 117 }; }

bool ShowKeys::eventFilter(QObject *o, QEvent *e) { return e->type() == QEvent::KeyPress && o == model->window && take(static_cast<QKeyEvent *>(e)); }

/// The keys belong to an open menu or sheet, or to a list or a button reached with Tab. In a list the row itself has the focus.
static bool belongsElsewhere(const QQuickItem *i) { for (; i; i = i->parentItem()) if (i->property("takesKeys").toBool() || i->inherits("QQuickOverlay") || i->inherits("QQuickPopupItem")) return true; return false; }

bool ShowKeys::take(QKeyEvent *e)
{
    if (model->context->ui()->mode() != u"show" || KeyShortcut::isRecording || model->questions->sheet().kind != Sheet::Kind::None || !model->hasFocus()) return false;
    const auto *item = model->window->activeFocusItem();
    if (belongsElsewhere(item)) return false;
    const KeyShortcut s(*e);
    if (!s.isValid()) return false;
    if (s.modifiers & ~quint32(KeyShortcut::Shift)) {
        // Many people know Ctrl+Shift+Z for it.
        if (s.modifiers == (KeyShortcut::Command | KeyShortcut::Shift) && s.keyCode == pos::Z && model->context->ui()->use(s).isEmpty()) { model->context->undo()->redo(model->document()); return true; }
        // Unless a shortcut of the user's is on that key.
        if (s.modifiers != KeyShortcut::Command || !model->context->ui()->use(s).isEmpty()) return false;
        return clip(s.keyCode);
    }
    // A button reached with Tab is pressed with Space and Enter.
    if (item && item->property("visualFocus").toBool() && (s.keyCode == pos::Space || s.keyCode == pos::Return || s.keyCode == pos::Enter)) return false;
    if (e->isAutoRepeat() && (s.keyCode == pos::Return || s.keyCode == pos::Enter || s.keyCode == pos::Delete || s.keyCode == pos::Backspace)) return true;
    return press(s.keyCode, s.modifiers & KeyShortcut::Shift);
}
bool ShowKeys::clip(int code)
{
    switch (code) {
    case pos::X: if (model->selection->ids().isEmpty()) return false; model->order->cut(model->selection->targets()); return true;
    case pos::C: if (model->selection->ids().isEmpty()) return false; model->order->copy(model->selection->targets()); return true;
    case pos::V: if (!model->order->canPaste()) return false; model->order->paste(); return true;
    case pos::A: if (!model->slides->count()) return false; model->selection->selectAll(); return true;
    default: return false;
    }
}
QString ShowKeys::name(int code)
{
    static const QHash<int, QString> pad = [] { QHash<int, QString> h; const int codes[] = {82, 83, 84, 85, 86, 87, 88, 89, 91, 92}; for (int i = 0; i < 10; ++i) h.insert(codes[i], QString::number(i)); return h; }();
    const QString c = pad.value(code, KeyShortcut(code, 0).character());
    return c.size() == 1 && ((c[0] >= u'A' && c[0] <= u'Z') || (c[0] >= u'0' && c[0] <= u'9')) ? c : QString();
}
bool ShowKeys::press(int code, bool shift)
{
    using namespace pos;
    switch (code) {
    case Space: case Right: case Down: case PageDown: model->step(1); return true;
    case Left: case Up: case PageUp: model->step(-1); return true;
    case Home: for (const auto &e : model->slides->list()) if (e.info->isEnabled) { const auto first = e; model->selection->select(first.id); model->show(first); break; } return true;
    case Return: case Enter: if (model->typed().isEmpty()) model->showSelected(); else model->commitNumber(); return true;
    case Escape:
        if (model->typed().isEmpty() && model->selection->count() < 2) return false;
        model->setTyped({});
        if (model->selection->count() > 1) model->selection->set({});
        return true;
    case Backspace: case Delete:
        if (!model->typed().isEmpty()) model->untype();
        else if (model->side == ShowModel::Side::Sidebar) model->library->removeChosen();
        else if (model->selection->ids().isEmpty()) return false;
        else model->order->remove(model->selection->targets());
        return true;
    default: break;
    }
    if (shift) return false;
    const QString c = name(code);
    if (c.isEmpty()) return false;
    if (c[0] >= u'A') return model->press(c);
    if (model->typed().isEmpty() && std::any_of(model->slides->list().begin(), model->slides->list().end(), [&](const SlideEntry &e) { return e.info->hotKey == c; })) return model->press(c);
    model->type(c);
    return true;
}

} // namespace amvon
