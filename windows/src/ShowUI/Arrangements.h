#pragma once
#include "OnAir.h"
#include "Questions.h"

namespace amvon {

/// Orders in which the groups of the open presentation are played, and the row of chips they are edited with. In QML: `Show.arrangements`.
class Arrangements : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    /// The editor is open over the slides.
    Q_PROPERTY(bool isOpen READ isOpen WRITE setOpen NOTIFY openChanged)
    /// One is in use; otherwise the groups are played as they stand.
    Q_PROPERTY(bool isArranged READ isArranged NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    /// [{name, color, missing, playing}] in the order they are played, and [{name, color}] of all groups.
    Q_PROPERTY(QVariantList order READ orderChips NOTIFY orderChanged)
    Q_PROPERTY(QVariantList groups READ groupChips NOTIFY changed)
public:
    /// Keeps the choice with the playlist entry the presentation was opened from. False when it was opened by itself.
    using Keeper = std::function<bool(const std::optional<QString> &id, PresentationDocument *d)>;
    Arrangements(SlideList *s, const OnAir *a, Questions *q, Keeper keeper, QObject *parent = nullptr);

    bool isOpen() const { return open; }
    void setOpen(bool v) { if (v == open) return; open = v; emit openChanged(); }
    std::optional<QString> id() const { const auto *a = slides->arrangement(); return a ? std::optional(a->id()) : std::nullopt; }
    bool isArranged() const { return slides->arrangement(); }
    QString name() const { const auto *a = slides->arrangement(); return a ? a->name() : QStringLiteral("Group order"); }
    QVariantList orderChips() const;
    QVariantList groupChips() const;

    void use(const std::optional<QString> &id);
    void add(const QString &name);
    void duplicate(const QString &name);
    void remove();
    /// Asks for the name of a new one.
    Q_INVOKABLE void ask();
    /// Changes the one in use. Positions count all its entries.
    void edit(const QString &name, const std::function<void(QStringList &)> &f);
    /// By the place of the group among those that are shown.
    void removeGroup(int occurrence);
    // The chips, by their place in the row
    Q_INVOKABLE void removeChip(int at);
    Q_INVOKABLE void moveChip(int from, int before);
    Q_INVOKABLE void repeatChip(int at);
    Q_INVOKABLE void addChip(int group);
signals:
    void openChanged();
    void changed();
    void orderChanged();
private:
    SlideList *slides;
    const OnAir *air;
    Questions *questions;
    Keeper keeper;
    bool open = false;
};

} // namespace amvon
