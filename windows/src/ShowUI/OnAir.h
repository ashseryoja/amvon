#pragma once
#include "SlideList.h"

namespace amvon {

/// Which of the slides are on the screens, and what is there when it is another presentation. Keeps them right while their presentation is edited. In QML: `Show.air`.
class OnAir : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    /// The name of the presentation on air when it is not the one being looked at.
    Q_PROPERTY(QString elsewhere READ elsewhereName NOTIFY elsewhereChanged)
public:
    OnAir(AppContext *c, SlideList *s, const OptionsModel *o, QObject *parent = nullptr);

    const QString &liveID() const { return live; }
    const QString &announcedID() const { return announced; }
    /// The slide on air on the layer this presentation belongs to.
    QString currentID() const { return slides->announces() ? (announced.isEmpty() ? live : announced) : live.isEmpty() ? announced : live; }
    /// The file on air when it is not the open one.
    const QString &elsewhere() const { return other; }
    QString elsewhereName() const;
    /// The presentation on the announcements layer, open or not.
    const QString &announcedPath() const { return over; }
    /// Opens what is on air.
    Q_INVOKABLE void goThere();

    /// What is on air or the slides have changed.
    void follow();
    /// The number, the neighbours and, if wanted, the picture of what is on air from this presentation.
    void reconcile(PresentationDocument *d);
signals:
    void changed();
    void elsewhereChanged();
    void announcedPathChanged();
    void reveal(int row);
    /// The slide on air was this one and is that one now; the same when something else changed.
    void moved(const QString &was, const QString &now);
private:
    /// The slide of this presentation that is on air.
    QString find(const std::optional<LiveSlide> &s) const;
    void watch();
    void reconcile(PresentationDocument *d, bool announcement);

    AppContext *context;
    SlideList *slides;
    const OptionsModel *options;
    QString live, announced, other, over;
    QSet<QString> watched;
    QList<QMetaObject::Connection> links;
};

} // namespace amvon
