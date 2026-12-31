#include "Undo.h"
#include "Documents.h"
#include <QDateTime>
#include <utility>

namespace amvon {

quint64 UndoHub::turns = 0;

void UndoHub::begin() { if (depth++ == 0) { group.clear(); running.clear(); } }
void UndoHub::end()
{
    if (--depth > 0) return;
    const auto all = std::exchange(group, {});
    if (!all.isEmpty()) add(all.size() == 1 ? all.first() : joined(all));
    running.clear();
}
UndoHub::Step UndoHub::joined(const QList<Step> &steps)
{
    return {steps.first().name, [steps] {
        QList<Step> back;
        for (auto i = steps.crbegin(); i != steps.crend(); ++i) back.append(i->run());
        return joined(back);
    }};
}
void UndoHub::add(Step back)
{
    if (depth > 0) { group.append(std::move(back)); return; }
    back.turn = turn();
    done.append(std::move(back));
    if (done.size() > 200) done.removeFirst();
    undone.clear();
    running.clear();
    emit changed();
}
bool UndoHub::goesOn(const QString &key)
{
    if (depth > 0) return false;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (running != key || done.isEmpty() || done.last().turn != turns || now - since > 1000) return false;
    since = now;
    return true;
}
void UndoHub::began(const QString &key) { reached.reset(); if (depth > 0) return; running = key; since = QDateTime::currentMSecsSinceEpoch(); }
bool UndoHub::move(QList<Step> &from, QList<Step> &to)
{
    if (from.isEmpty()) return false;
    const auto run = from.takeLast().run;
    auto back = run();
    back.turn = turn();
    to.append(std::move(back));
    return true;
}
void UndoHub::clear()
{
    running.clear();
    if (done.isEmpty() && undone.isEmpty()) return;
    done.clear();
    undone.clear();
    emit changed();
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
