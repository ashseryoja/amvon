#pragma once
#include "Screens/Outputs/OutputSurface.h"
#include <qqmlregistration.h>

namespace amvon::setup {

/// One output of a screen, drawn the way its window draws it: its part, bent, blended, corrected, with the test picture.
/// `SurfacePreview { screen: id; output: 0 }`
class SurfacePreview : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString screen READ screen WRITE setScreen NOTIFY changed)
    Q_PROPERTY(int output READ output WRITE setOutput NOTIFY changed)
    /// Round corners, cut without a layer of its own; a line drawn along the edge covers the steps.
    Q_PROPERTY(double radius READ radius WRITE setRadius NOTIFY changed)
public:
    explicit SurfacePreview(QQuickItem *parent = nullptr);
    QString screen() const { return id.isNull() ? QString() : text(id); }
    void setScreen(const QString &s);
    int output() const { return number; }
    void setOutput(int n);
    double radius() const { return round; }
    void setRadius(double r);
    /// What is drawn; nothing for an output that does not exist.
    const OutputSurface *drawn() const { return surface; }
signals:
    void changed();
protected:
    void componentComplete() override;
    void geometryChange(const QRectF &now, const QRectF &before) override;
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
private:
    void refresh();
    QUuid id;
    int number = 0;
    double round = 0;
    OutputSurface *surface = nullptr;
};

} // namespace amvon::setup
