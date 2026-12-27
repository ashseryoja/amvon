#include "WindowKeys.h"
#include <QGuiApplication>
#include <QPointer>
#include <QQuickWindow>

namespace amvon {

std::function<QWindow *()> WindowKeys::front = [] { return QGuiApplication::focusWindow(); };
QList<WindowKeys *> WindowKeys::all;

WindowKeys::WindowKeys(QQuickItem *parent) : QQuickItem(parent) { all.append(this); }
WindowKeys::~WindowKeys() { all.removeAll(this); }
void WindowKeys::componentComplete()
{
    QQuickItem::componentComplete();
    // Who asked for keys before still gets them, after us. By now every module has said what it wants.
    static QPointer<UIRegistry> known;
    auto *ui = AppContext::instance() ? AppContext::instance()->ui() : nullptr;
    if (!ui || known == ui) return;
    known = ui;
    ui->keysFirst = [others = ui->keysFirst](const KeyShortcut &s, bool typing) { return take(s, typing) || (others && others(s, typing)); };
}
bool WindowKeys::take(const KeyShortcut &s, bool typing)
{
    const auto *w = front();
    for (auto *k : std::as_const(all)) {
        if (!w || k->window() != w || !k->isVisible()) continue;
        for (const auto &key : std::as_const(k->keys)) {
            const auto mine = KeyShortcut::parse(key);
            // While something is typed its own keys stay with the field.
            if (!mine.matches(s) || (typing && (s.keyName() == u"Left" || s.keyName() == u"Right" || s.character() == u"Z" || s.character() == u"Y"))) continue;
            emit k->pressed(key);
            return true;
        }
    }
    return false;
}

} // namespace amvon
