#pragma once
#include "RowSelection.h"
#include "Rows.h"
#include "RunningOrder.h"
#include "SlideLooks.h"
#include <QPointer>

namespace amvon {

/// The slides of the open presentation in running order, for the grid, the list and the text view. Whatever changes touches only the rows it concerns. In QML: `Show.slides`.
class SlideList : public RowModel<SlideEntry> {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(int count READ count NOTIFY changed)
    /// Width by height of the highest slide: all cells of the grid are as high as this one.
    Q_PROPERTY(qreal aspect READ aspect NOTIFY changed)
    /// They go to the announcements layer.
    Q_PROPERTY(bool announces READ announces NOTIFY changed)
public:
    enum Role { KeyRole = Qt::UserRole, NumberRole, PictureRole, SymbolRole, CountingRole, GroupNameRole, GroupColorRole, OpensRole, ClosesRole, LabelRole, LabelColorRole, HotKeyRole, EnabledRole, SignsRole, WordsRole,
                SelectedRole, LiveRole, AnnouncedRole, TypedRole, MarkRole, SpokenRole, ShapeRole };
    /// Where a drop would land.
    struct Mark {
        enum Place { None, Before, After, Onto };
        Place place = None;
        QString id;
        bool operator==(const Mark &) const = default;
    };
    SlideList(AppContext *c, const SlideLooks *l, QObject *parent = nullptr);
    QVariant data(const QModelIndex &i, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // The presentation
    PresentationDocument *document() const { return doc; }
    /// Another presentation, or none. Its slides come with `rebuild`.
    void setDocument(PresentationDocument *d);
    /// Reads the slides again after a change. `changed` is told by the owner, when everything else that goes by the slides has followed them.
    void rebuild();
    static QList<SlideEntry> entriesOf(const ProPresentation &p, const std::optional<QString> &arrangement, const QHash<QString, QString> &keys, QHash<QString, std::shared_ptr<const SlideInfo>> &cache);
    /// One step of undo in the open presentation.
    void edit(const QString &name, const std::function<void(ProPresentation &)> &f) { if (doc) doc->edit(name, f); }
    bool announces() const { return doc && doc->isAnnouncement(); }
    /// The arrangement the slides are in; null for the order of the groups.
    const ProArrangement *arrangement() const { return doc ? order::arrangement(doc->content(), doc->arrangement() ? doc->arrangement() : doc->content().selectedArrangementID()) : nullptr; }

    // The rows
    int count() const { return int(rows.size()); }
    qreal aspect() const { return tallest; }
    int rowOf(const QString &id) const { return places.value(id, -1); }
    Q_INVOKABLE QString idAt(int row) const { return row >= 0 && row < count() ? rows[row].id : QString(); }
    const SlideEntry *entry(const QString &id) const { const int r = rowOf(id); return r < 0 ? nullptr : &rows[r]; }
    /// Width by height of the picture of a slide.
    Q_INVOKABLE qreal shapeOf(int row) const { return data(index(row), ShapeRole).toReal(); }
    std::optional<SlideFacts> facts(const SlideEntry &e) const { return looks->facts(*e.info); }

    // What the other parts of the page tell about the rows
    void setPicked(const Cues &ids);
    void setOnAir(const QString &live, const QString &announced);
    void setTyped(const QString &number);
    void setMark(const Mark &m);
    const Mark &mark() const { return target; }
signals:
    void changed();
private:
    void setEntries(const QList<SlideEntry> &next);
    void touchID(const QString &id, const QList<int> &roles) { if (!id.isEmpty()) touch(rowOf(id), roles); }
    QHash<QString, QString> groupKeys() const;

    AppContext *context;
    const SlideLooks *looks;
    QPointer<PresentationDocument> doc;
    QHash<QString, std::shared_ptr<const SlideInfo>> infos;
    QHash<QString, int> places;
    double tallest = 16.0 / 9;
    Cues picked;
    QString live, announced, typed;
    Mark target;
};

} // namespace amvon
