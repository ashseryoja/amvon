#pragma once
#include "SlideMedia.h"
#include "SlideOrder.h"
#include <QQuickItem>

namespace amvon {

/// Slides dragged with the mouse, and what is dropped on them. In QML: `Show.drag`.
class SlideDrag : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
public:
    SlideDrag(AppContext *c, SlideList *s, const SlideSelection *chosen, SlideOrder *o, SlideChanges *h, SlideMedia *m, QObject *parent = nullptr) : QObject(parent), context(c), slides(s), selection(chosen), order(o), changes(h), media(m) {}
    /// Returns when it is over.
    Q_INVOKABLE void start(int row, QQuickItem *from);
    /// Shows where a drop would land. `row` −1: nowhere.
    Q_INVOKABLE void hold(int row, int place);
    Q_INVOKABLE void dropSlides(bool copying);
    Q_INVOKABLE void dropThings(int row);
    /// What is under the pointer now, by the keys of the rows.
    Cues dragged;
private:
    AppContext *context;
    SlideList *slides;
    const SlideSelection *selection;
    SlideOrder *order;
    SlideChanges *changes;
    SlideMedia *media;
};

} // namespace amvon
