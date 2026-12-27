#pragma once
#include "Core/Models.h"
#include "RichText.h"
#include <QObject>
#include <QPointF>
#include <QRectF>
#include <QVariant>
#include <qqmlregistration.h>

namespace amvon {

/// What `TextFitFields.qml` shows and gives back.
namespace textfit {
/// {fills, size, isEven, smallest, largest}; a limit that is open is null. With an element also `shown`, how big the letters are now, and `fits`, false when words are cut off.
QVariantMap map(const TextFit &f);
QVariantMap map(const ProElement &e);
/// One change of the fields: {fills}, {size}, {smallest} or {largest}. A size of its own makes all letters even and the size fixed; limits push each other.
void take(TextFit &f, const QVariantMap &change);
}

/// The boxes of a slide for `BoxCanvas.qml`.
class SlideBoxes : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariant slide READ slide WRITE setSlide NOTIFY changed)
    /// [{id, name, x, y, width, height, rotation}], back to front, in points of the slide.
    Q_PROPERTY(QVariantList boxes READ boxes NOTIFY changed)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(QSizeF size READ size NOTIFY changed)
public:
    using QObject::QObject;
    QVariant slide() const { return QVariant::fromValue(current); }
    void setSlide(const QVariant &v);
    const QVariantList &boxes() const { return list; }
    int count() const { return int(list.size()); }
    QSizeF size() const { return current.raw.isEmpty() ? QSizeF(1920, 1080) : current.size().size(); }
    /// The slide after a drag of one of its boxes that began at `from` and went `by`.
    Q_INVOKABLE QVariant dragged(const QString &id, const QRectF &from, const QPointF &by, bool resizes) const;
    /// The same for the arrow keys, without the pull.
    Q_INVOKABLE QVariant moved(const QString &id, const QPointF &by) const;
    /// Where a drag leaves an element, in whole points of the slide. Edges and the centre of the screen pull a little.
    static QRectF dragged(const QRectF &f, const QPointF &by, bool resizes, const QSizeF &slide);
signals:
    void changed();
    void countChanged();
private:
    QVariant with(const QString &id, const QRectF &f) const;
    ProSlide current;
    QVariantList list;
};

/// Size on the screen and what happens at the end, for `MediaChoiceMenu.qml` and for menus made elsewhere.
class MediaChoices : public QObject {
    Q_OBJECT
    QML_ELEMENT
    /// A `MediaItem`.
    Q_PROPERTY(QVariant item READ item WRITE setItem NOTIFY changed)
    /// Something can follow, as in a playlist of the bins. On a slide nothing does.
    Q_PROPERTY(bool inList READ isInList WRITE setInList NOTIFY changed)
    /// [{title, isHeader, checked, choice}]; a row without a `choice` only tells how it is.
    Q_PROPERTY(QVariantList rows READ rows NOTIFY changed)
public:
    using QObject::QObject;
    QVariant item() const { return current ? QVariant::fromValue(*current) : QVariant(); }
    void setItem(const QVariant &v);
    bool isInList() const { return follows; }
    void setInList(bool v) { if (v == follows) return; follows = v; emit changed(); }
    QVariantList rows() const { return current ? rows(*current, follows) : QVariantList(); }
    static QVariantList rows(const MediaItem &i, bool inList);
    /// Makes the choice for an item; one that cannot have it stays as it is, because a choice is made for all that are selected.
    static void apply(const QString &choice, MediaItem &i, bool inList = true);
signals:
    void changed();
private:
    std::optional<MediaItem> current;
    bool follows = true;
};

} // namespace amvon
