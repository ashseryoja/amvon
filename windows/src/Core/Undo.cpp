#include "Undo.h"
#include "Documents.h"
#include <QDateTime>

namespace amvon {

quint64 UndoHub::turns = 0;

void UndoHub::add(Step back)
{
    back.turn = turn();
    done.append(std::move(back));
    if (done.size() > 200) done.removeFirst();
    undone.clear();
    running.clear();
    emit changed();
}
bool UndoHub::goesOn(const QString &key)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (running != key || done.isEmpty() || done.last().turn != turns || now - since > 1000) return false;
    since = now;
    return true;
}
void UndoHub::began(const QString &key) { running = key; since = QDateTime::currentMSecsSinceEpoch(); }
bool UndoHub::move(QList<Step> &from, QList<Step> &to)
{
    if (from.isEmpty()) return false;
    const auto run = from.takeLast().run;
    auto back = run();
    back.turn = turn();
    to.append(std::move(back));
    return true;
}
bool UndoHub::undoLists() { running.clear(); if (!move(done, undone)) return false; emit changed(); return true; }
bool UndoHub::undo(PresentationDocument *open)
{
    if (open && open->canUndo() && (done.isEmpty() || open->undoTurn() > done.last().turn)) { open->undo(); return true; }
    return undoLists();
}
bool UndoHub::redo(PresentationDocument *open)
{
    if (open && open->canRedo() && (undone.isEmpty() || open->redoTurn() > undone.last().turn)) { open->redo(); return true; }
    running.clear();
    if (!move(undone, done)) return false;
    emit changed();
    return true;
}
bool UndoHub::canUndo(const PresentationDocument *open) const { return !done.isEmpty() || (open && open->canUndo()); }
bool UndoHub::canRedo(const PresentationDocument *open) const { return !undone.isEmpty() || (open && open->canRedo()); }
QString UndoHub::undoName(const PresentationDocument *open) const
{
    if (open && open->canUndo() && (done.isEmpty() || open->undoTurn() > done.last().turn)) return open->undoName();
    return done.isEmpty() ? QString() : done.last().name;
}
QString UndoHub::redoName(const PresentationDocument *open) const
{
    if (open && open->canRedo() && (undone.isEmpty() || open->redoTurn() > undone.last().turn)) return open->redoName();
    return undone.isEmpty() ? QString() : undone.last().name;
}

} // namespace amvon
