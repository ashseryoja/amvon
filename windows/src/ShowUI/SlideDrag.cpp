#include "SlideDrag.h"
#include "Core/Desktop.h"
#include "DragPicture.h"
#include "Drops.h"

namespace amvon {

void SlideDrag::start(int row, QQuickItem *from)
{
    const QString id = slides->idAt(row);
    if (id.isEmpty()) return;
    const auto &e = *slides->entry(id);
    dragged = selection->ids().contains(id) ? selection->ids() : Cues{id};
    auto data = order->data(selection->targets(id));
    const auto f = slides->facts(e);
    const auto picture = dragpicture::slide(f && f->picture ? f->picture : e.info->slide, int(dragged.size()), from);
    amvon::drag(from, std::move(data), picture, Qt::MoveAction | Qt::CopyAction);
    dragged.clear();
    slides->setMark({});
}
void SlideDrag::hold(int row, int place)
{
    using Mark = SlideList::Mark;
    const QString id = slides->idAt(row);
    slides->setMark(id.isEmpty() || place < 1 || place > 3 ? Mark() : Mark{Mark::Place(place), id});
}
void SlideDrag::dropSlides(bool copying)
{
    const auto at = slides->mark();
    const Cues ids = dragged;
    slides->setMark({});
    if (!ids.isEmpty()) order->drop(ids, at, copying);
}
void SlideDrag::dropThings(int row)
{
    slides->setMark({});
    const auto *e = slides->entry(slides->idAt(row));
    if (!e) return;
    const Cargo c = DropZone::cargo();
    const QString id = e->id, cue = e->cueID();
    QList<MediaItem> items = c.media;
    for (const auto &f : c.files) if (const auto m = mediafiles::item(f)) items.append(*m);
    const bool took = media->attach(items, id);
    QList<ProAction> all;
    for (const auto &x : c.commands) if (const auto a = actions::action(x, *context->workspace())) all.append(*a);
    changes->add(all, {cue});
    if (!took && all.isEmpty()) desktop::beep();
}

} // namespace amvon
