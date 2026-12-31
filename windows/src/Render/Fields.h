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

/// What `TransitionFields.qml` shows and gives back: {kind, duration}.
namespace transitions {
QVariantMap map(const Transition &t);
/// What is missing stays as in `now`. The length is held within what a transition may take.
Transition read(const QVariantMap &m, Transition now = {});
}

/// In QML: `Transitions.kinds`, the ways something changes into the next, for a `Choice`.
class Transitions : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantList kinds READ kinds CONSTANT)
    /// How long a transition may take, in seconds.
    Q_PROPERTY(double shortest MEMBER shortest CONSTANT)
    Q_PROPERTY(double longest MEMBER longest CONSTANT)
public:
    using QObject::QObject;
    static QVariantList kinds();
    Q_INVOKABLE static QString title(int kind) { return amvon::title(Transition::Kind(kind)); }
    static constexpr double least = 0.1, most = 60;
    double shortest = least, longest = most;
};
/// In QML: `FontList.find(words, fitting)`, for `FontField.qml`.
class FontList : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
public:
    using QObject::QObject;
    static QStringList recent();
    Q_INVOKABLE static void remember(const QString &family);
    /// [{title, font, section}]: those chosen lately, then those that `fit` the letters of a text, then all others; only those with the words when something is looked for.
    Q_INVOKABLE static QVariantList find(const QString &words, const QStringList &fitting = {});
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
