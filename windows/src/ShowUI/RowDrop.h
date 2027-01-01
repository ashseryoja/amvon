#pragma once
#include <QObject>
#include <qqmlregistration.h>

class QQuickItem;

namespace amvon {

class LibraryModel;

/// Dragging out of the sidebar, and what is dropped on its rows. In QML: `Show.library.drop`.
class RowDrop : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
public:
    explicit RowDrop(LibraryModel *l);

    // Dragging. Returns when it is over.
    Q_INVOKABLE void dragRow(int row, QQuickItem *from);
    Q_INVOKABLE void dragSource(int row, QQuickItem *from);
    Q_INVOKABLE void dragFound(int row, QQuickItem *from);

    /// What is held over this library, playlist or folder: 0 it cannot be dropped, 1 it goes into it, 2 it lands beside it.
    Q_INVOKABLE int takes(int source, const QString &kind) const;
    /// `after`: behind it, for what lands beside it.
    Q_INVOKABLE void dropOnSource(int row, bool after, bool copying);
    /// A file held over a placeholder fills it.
    Q_INVOKABLE bool fills(int row, const QString &kind) const;
    /// Before this row, or at the end with −1. `into`: a placeholder is filled.
    Q_INVOKABLE void dropOnRow(int row, bool into);
private:
    LibraryModel *library;
};

} // namespace amvon
