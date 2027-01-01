#pragma once
#include "SlideList.h"

namespace amvon {

/// The chosen slides: what a menu or a command acts on. Every place where slides are worked on, such as the editor, chooses the same ones. In QML: `Show.selection`.
class SlideSelection : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(int count READ count NOTIFY changed)
public:
    SlideSelection(DocumentStore *d, SlideList *s, QObject *parent = nullptr);

    const Cues &ids() const { return rows.ids; }
    int count() const { return int(rows.ids.size()); }
    /// Slides a menu or command acts on: the selection when it holds the clicked slide, otherwise only that slide.
    Cues targets(const QString &id = {}) const;
    /// The last chosen slide in running order, and the row of the first one, or −1.
    QString lastCue() const;
    int firstRow() const;

    /// A click with Shift still reaches from the slide it did before.
    void set(const Cues &ids) { auto r = rows; r.ids = ids; take(r); }
    void clear() { take({}); }
    /// Shows it as well, as far as the page has to move for that.
    void select(const QString &id);
    /// The same without moving the page.
    void choose(const QString &id) { RowSelection r; r.select(id); take(r); }
    /// A click on a slide; true for a plain one. The second click of two changes nothing.
    bool click(const QString &id, Qt::KeyboardModifiers m, int count);
    void selectGroup(const SlideEntry &e);
    void selectAll();
    /// Selects slides by cue, after a change that made or moved them.
    void selectCues(const QStringList &ids);
    /// The slides were read again: those that are gone are not chosen any more.
    void keep();
    /// Who sees the shown slide chosen goes on from there: with Shift, with Enter, in the editor. Any other choice of the operator's stays.
    void follow(const QString &was, const QString &now) { auto r = rows; r.follow(was, now); take(r); }

    /// A frame drawn over the slides: what it touches is added to what was selected before with Ctrl or Shift.
    Q_INVOKABLE void beginFrame() { beforeFrame = rows.ids; }
    void frame(const QList<int> &rows, bool adding);
    /// The slides stand in `columns`, one every `pitch`, each as big as `cell`.
    Q_INVOKABLE void frame(const QRectF &r, int columns, const QSizeF &pitch, const QSizeF &cell, bool adding);
signals:
    void changed();
    void reveal(int row);
    void framed();
private:
    void take(const RowSelection &r);
    void publish() { documents->setSelectedCues(targets()); }
    /// Another place, such as the editor, says which slide is being worked on.
    void listen();

    DocumentStore *documents;
    SlideList *slides;
    RowSelection rows;
    Cues beforeFrame;
};

} // namespace amvon
