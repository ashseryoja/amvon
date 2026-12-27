#pragma once
#include "LiveValues.h"
#include "OutputView.h"
#include <QQuickItem>
#include <qqmlregistration.h>

namespace amvon {

/// A picture of one slide. `SlideThumbnail { slide: model.slide; radius: 6 }`: drawn off the main thread and kept until the slide changes.
/// Models hand slides on as they are: `QVariant::fromValue(ProSlide)`.
class SlideThumbnail : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariant slide READ slide WRITE setSlide NOTIFY slideChanged)
    /// Puts the slide into the common style of a screen first: the identifier of an audience screen, or "" for the slide as it is in the file.
    Q_PROPERTY(QString screenID MEMBER screenID NOTIFY slideChanged)
    /// Shows what timers and other live texts say now, and follows them.
    Q_PROPERTY(bool live MEMBER isLive NOTIFY slideChanged)
    Q_PROPERTY(qreal radius MEMBER radius NOTIFY slideChanged)
public:
    explicit SlideThumbnail(QQuickItem *parent = nullptr);
    ~SlideThumbnail() override;
    QVariant slide() const { return QVariant::fromValue(current); }
    void setSlide(const QVariant &v);
signals:
    void slideChanged();
protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
    void geometryChange(const QRectF &now, const QRectF &before) override;
private:
    void request();
    ProSlide current;
    QString screenID;
    bool isLive = false, isWaiting = false;
    qreal radius = 0;
    int generation = 0;
    QImage picture;
    bool isNew = false;
};

} // namespace amvon
