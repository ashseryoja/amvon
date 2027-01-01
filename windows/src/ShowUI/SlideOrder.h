#pragma once
#include "OnAir.h"
#include "SlideSelection.h"
#include <QMimeData>
#include <memory>

namespace amvon {

/// Which slides there are and where they stand: adding, copying, moving and removing them. In QML: `Show.order`.
class SlideOrder : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
public:
    SlideOrder(SlideList *s, SlideSelection *c, const OnAir *a, const OptionsModel *o, QObject *parent = nullptr) : QObject(parent), slides(s), selection(c), air(a), options(o) {}
    /// Behind this slide, the last chosen one, the one on air, or at the end.
    Q_INVOKABLE void addSlide(const QString &after = {});
    void remove(const Cues &ids);
    void duplicate(const Cues &ids);
    /// Slides as they go to the clipboard and along with the mouse; nothing when there are none.
    std::unique_ptr<QMimeData> data(const Cues &ids) const;
    void copy(const Cues &ids);
    void cut(const Cues &ids) { copy(ids); remove(ids); }
    bool canPaste() const;
    void paste(const QString &after = {});
    /// Behind the last slide, for a presentation chosen in a list.
    void pasteAtEnd() { paste(slides->idAt(slides->count() - 1)); }
    /// Puts dragged slides next to another one. Complete groups dropped at the edge of a group stay groups.
    void drop(const Cues &ids, const SlideList::Mark &at, bool copying);
private:
    /// The slide new ones come behind: this one, or the last that is chosen.
    QString beside(const QString &id) const { const auto *e = slides->entry(id); return e ? e->cueID() : selection->lastCue(); }

    SlideList *slides;
    SlideSelection *selection;
    const OnAir *air;
    const OptionsModel *options;
};

} // namespace amvon
