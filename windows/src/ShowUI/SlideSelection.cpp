#include "SlideSelection.h"
#include <QRectF>
#include <algorithm>

namespace amvon {

SlideSelection::SlideSelection(DocumentStore *d, SlideList *s, QObject *parent) : QObject(parent), documents(d), slides(s) { connect(d, &DocumentStore::selectedCuesChanged, this, &SlideSelection::listen); }

void SlideSelection::take(const RowSelection &r)
{
    const bool isSame = r.ids == rows.ids;
    rows = r;
    if (isSame) return;
    slides->setPicked(rows.ids);
    publish();
    emit changed();
}
void SlideSelection::listen()
{
    const auto ids = documents->selectedCues();
    if (ids == targets()) return;
    const QStringList all(ids.begin(), ids.end());
    const auto keys = keysOf(all);
    const auto &entries = slides->list();
    if (std::any_of(entries.begin(), entries.end(), [&](const SlideEntry &e) { return keys.contains(e.info->key); })) selectCues(all);
}
void SlideSelection::keep()
{
    auto left = rows;
    left.keep([this](const QString &id) { return slides->rowOf(id) >= 0; });
    take(left);
    publish();
}

// MARK: What is chosen
Cues SlideSelection::targets(const QString &id) const
{
    Cues r;
    if (!id.isEmpty() && !rows.ids.contains(id)) { if (const auto *e = slides->entry(id)) r.insert(e->cueID()); return r; }
    for (const auto &x : rows.ids) if (const auto *e = slides->entry(x)) r.insert(e->cueID());
    return r;
}
QString SlideSelection::lastCue() const
{
    const auto &l = slides->list();
    for (qsizetype i = l.size() - 1; i >= 0; --i) if (rows.ids.contains(l[i].id)) return l[i].cueID();
    return {};
}
int SlideSelection::firstRow() const
{
    int r = -1;
    for (const auto &id : rows.ids) if (const int x = slides->rowOf(id); x >= 0 && (r < 0 || x < r)) r = x;
    return r;
}

// MARK: Choosing
void SlideSelection::select(const QString &id) { auto r = rows; r.select(id); take(r); emit reveal(slides->rowOf(id)); }
bool SlideSelection::click(const QString &id, Qt::KeyboardModifiers m, int count)
{
    auto next = rows;
    const bool isPlain = next.click(id, m, [this](const QString &x) { return slides->rowOf(x); }, [this](int row) { return slides->idAt(row); });
    if (!isPlain || count == 1) take(next);
    return isPlain;
}
void SlideSelection::selectGroup(const SlideEntry &e)
{
    RowSelection r;
    for (const auto &x : slides->list()) if (x.group.occurrence == e.group.occurrence) r.ids.insert(x.id);
    r.anchor = e.id;
    take(r);
}
void SlideSelection::selectAll() { Cues s; for (const auto &e : slides->list()) s.insert(e.id); set(s); }
void SlideSelection::selectCues(const QStringList &ids)
{
    const auto keys = keysOf(ids);
    Cues seen;
    RowSelection r;
    for (const auto &e : slides->list()) if (keys.contains(e.info->key) && !seen.contains(e.info->key)) { seen.insert(e.info->key); r.ids.insert(e.id); if (r.anchor.isEmpty()) r.anchor = e.id; }
    take(r);
    if (!r.anchor.isEmpty()) emit reveal(slides->rowOf(r.anchor));
}
void SlideSelection::frame(const QList<int> &touched, bool adding)
{
    auto next = rows;
    next.ids = adding ? beforeFrame : Cues();
    for (const int r : touched) if (const QString id = slides->idAt(r); !id.isEmpty()) next.ids.insert(id);
    if (!touched.isEmpty()) next.anchor = slides->idAt(touched.first());
    take(next);
    emit framed();
}
void SlideSelection::frame(const QRectF &r, int columns, const QSizeF &pitch, const QSizeF &cell, bool adding)
{
    QList<int> touched;
    const auto box = r.normalized();
    for (int line = qMax(0, int(box.top() / pitch.height())); line <= int(box.bottom() / pitch.height()); ++line)
        for (int c = 0; c < columns; ++c) if (const int i = line * columns + c; i < slides->count() && box.intersects(QRectF(QPointF(c * pitch.width(), line * pitch.height()), cell))) touched.append(i);
    frame(touched, adding);
}

} // namespace amvon
