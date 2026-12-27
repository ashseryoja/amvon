#pragma once
#include "LiveValues.h"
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

/// Everything on air for one screen: an audience screen's layers, or a stage screen's layout. Real outputs, on-screen previews, NDI and recording all use it, so they always agree.
/// `OutputView { screenID: modelData.id }`. It keeps the proportions of the screen inside its own size.
class OutputView : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString screenID READ screenText WRITE setScreenText NOTIFY screenChanged)
public:
    explicit OutputView(QQuickItem *parent = nullptr);
    ~OutputView() override;
    QUuid screen() const;
    void setScreen(const QUuid &id);
    QString screenText() const { return text(screen()); }
    void setScreenText(const QString &s) { setScreen(QUuid(s)); }
    /// Shows this Look instead of the one on air, to judge it before using it.
    void setLook(const std::optional<LookSpec> &look);
    /// Shows this stage layout instead of the screen's own, for the layout editor.
    void setLayout(const std::optional<StageLayoutSpec> &layout);
    /// Leaves out the background, so the transparent parts can become a key signal.
    void setKey(bool v);
    /// Draws at once, without transitions unless asked for. Changes on air do not need this: they are picked up by themselves and drawn in the background.
    Q_INVOKABLE void refresh(bool animated = false);
    /// True while something moves: a transition, a build, scrolling words, a video. NDI and recording send still pictures less often.
    bool isMoving() const;
signals:
    void screenChanged();
protected:
    void geometryChange(const QRectF &now, const QRectF &before) override;
private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace amvon
