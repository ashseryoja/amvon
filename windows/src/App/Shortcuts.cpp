#include "Shortcuts.h"
#include <QCoreApplication>
#include <QKeyEvent>
#include <QQuickItem>
#include <QQuickWindow>

namespace amvon {

bool Shortcuts::isTyping(QObject *window)
{
    const auto *w = qobject_cast<QQuickWindow *>(window);
    const auto *i = w ? w->activeFocusItem() : nullptr;
    return i && i->property("cursorPosition").isValid() && !i->property("readOnly").toBool();
}
bool Shortcuts::eventFilter(QObject *o, QEvent *e)
{
#ifndef Q_OS_MACOS
    if (e->type() == QEvent::MouseButtonPress || e->type() == QEvent::Wheel || e->type() == QEvent::FocusOut) onlyAlt = false;
    else if (e->type() == QEvent::KeyPress) { const auto *k = static_cast<QKeyEvent *>(e); if (!k->isAutoRepeat()) onlyAlt = k->key() == Qt::Key_Alt && !(k->modifiers() & ~Qt::AltModifier); }
    else if (e->type() == QEvent::KeyRelease && onlyAlt && !KeyShortcut::isRecording && static_cast<QKeyEvent *>(e)->key() == Qt::Key_Alt) { onlyAlt = false; emit menuWanted(); return true; }
#endif
    if (e->type() != QEvent::KeyPress || resending || !qobject_cast<QQuickWindow *>(o)) return false;
    auto *k = static_cast<QKeyEvent *>(e);
    if (k->key() == Qt::Key_Control || k->key() == Qt::Key_Shift || k->key() == Qt::Key_Alt || k->key() == Qt::Key_Meta) return false;
    const KeyShortcut s(*k);
    if (!s.isValid() || KeyShortcut::isRecording) return false;
    if (o->property("keepsKeys").toBool()) return false;
    const bool typing = isTyping(o);
    // Cut, copy, paste, undo and select all belong to the field while something is typed. With another alphabet Qt does not know them, so they are said again in Latin.
    static const QString editing = QStringLiteral("ACVXZY");
    if (typing && (s.modifiers & ~quint32(KeyShortcut::Shift)) == KeyShortcut::Command && !s.character().isEmpty() && editing.contains(s.character())) {
        const int latin = s.character().at(0).unicode();
        if (k->key() == latin) return false;
        QKeyEvent again(QEvent::KeyPress, latin, k->modifiers(), k->nativeScanCode(), k->nativeVirtualKey(), k->nativeModifiers());
        resending = true;
        QCoreApplication::sendEvent(o, &again);
        resending = false;
        return true;
    }
    // The page gets its own keys first when it asks for them, for example an open list or the slides.
    if ((!k->isAutoRepeat() || s.modifiers == 0 || s.modifiers == KeyShortcut::Command) && context->ui()->trigger(s, typing)) return true;
    if (k->key() == Qt::Key_F10 && k->modifiers() == Qt::NoModifier && !k->isAutoRepeat()) { emit menuWanted(); return true; }
    return false;
}

} // namespace amvon
