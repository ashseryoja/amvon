#pragma once
#include "LiveValues.h"
#include <QQuickItem>
#include <memory>
#include <qqmlregistration.h>

namespace amvon {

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
    void itemChange(ItemChange change, const ItemChangeData &value) override;
private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace amvon
