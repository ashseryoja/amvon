#pragma once
#include "Geometry.h"
#include "TestPattern.h"
#include <QQuickItem>

namespace amvon {

class OutputView;
class ColorItem;
class PictureItem;
class FinishItem;

/// What one output shows: its part of the screen, bent to the wall, corrected in colour and blended with its neighbours. Windows, signals and tests share it.
/// The usual output, with nothing to correct, is drawn directly; otherwise the picture is made first and finished in one step.
class OutputSurface : public QQuickItem {
    Q_OBJECT
public:
    OutputSurface(const OutputPlan::Item &item, QQuickItem *parent);
    ~OutputSurface() override;
    const OutputPlan::Item &item() const { return now; }
    void setItem(const OutputPlan::Item &item);
    /// `now`: draws it before it returns.
    void setPattern(std::optional<TestPattern> p, bool now = false);
    std::optional<TestPattern> pattern() const { return shown; }
    OutputView *picture() const { return view; }
    /// Draws at once, without transitions.
    void refresh(bool animated = false);
    /// Whether the next frame will differ from the last one.
    bool isMoving() const;
    /// The picture takes the way round through a correction.
    bool isFinished() const { return finish != nullptr; }
protected:
    void geometryChange(const QRectF &now, const QRectF &before) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;
private:
    void arrange();
    void drawPattern(bool now);
    OutputPlan::Item now;
    ColorItem *ground;          ///< black bars around the picture
    QQuickItem *crop;
    ColorItem *behind;
    OutputView *view;
    PictureItem *test;
    FinishItem *finish = nullptr;
    std::optional<TestPattern> shown;
    struct Drawn { TestPattern p; ProSize size; QString title; bool operator==(const Drawn &) const = default; };
    std::optional<Drawn> drawn;
};

} // namespace amvon
