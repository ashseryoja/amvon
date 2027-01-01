#pragma once
#include <QObject>
#include <QPointF>
#include <QVariant>
#include <QtQml/qqmlregistration.h>

class QQmlEngine;
class QJSEngine;

namespace amvon::editor {

/// What helps on the canvas, the same for every slide. Remembered between launches. In QML: `CanvasOptions`.
class CanvasOptions : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool showsGrid READ showsGrid WRITE setShowsGrid NOTIFY changed)
    /// Distance of grid lines in slide units.
    Q_PROPERTY(double gridStep READ gridStep WRITE setGridStep NOTIFY changed)
    Q_PROPERTY(bool snaps READ snaps WRITE setSnaps NOTIFY changed)
    Q_PROPERTY(bool showsRulers READ showsRulers WRITE setShowsRulers NOTIFY changed)
    Q_PROPERTY(bool showsGuides READ showsGuides WRITE setShowsGuides NOTIFY changed)
    Q_PROPERTY(bool showsSafeArea READ showsSafeArea WRITE setShowsSafeArea NOTIFY changed)
public:
    /// `kept`: write changes down for the next launch.
    CanvasOptions(QObject *parent, bool kept); // no default: QML would make one of its own instead of asking `create`
    static CanvasOptions *shared();
    static CanvasOptions *create(QQmlEngine *, QJSEngine *);
    bool showsGrid() const { return grid; }
    double gridStep() const { return step; }
    bool snaps() const { return snap; }
    bool showsRulers() const { return rulers; }
    bool showsGuides() const { return guides; }
    bool showsSafeArea() const { return safe; }
    /// How wide the strips of the rulers are, at the top and at the left.
    double ruler() const { return rulers ? 20 : 0; }
    bool isOnRuler(const QPointF &v) const { return rulers && (v.x() < ruler() || v.y() < ruler()); }
    void setShowsGrid(bool v) { put(grid, v, "grid"); }
    void setGridStep(double v) { put(step, qBound(2.0, v, 500.0), "gridStep"); }
    void setSnaps(bool v) { put(snap, v, "snaps"); }
    void setShowsRulers(bool v) { put(rulers, v, "rulers"); }
    void setShowsGuides(bool v) { put(guides, v, "guides"); }
    void setShowsSafeArea(bool v) { put(safe, v, "safeArea"); }
signals:
    void changed();
private:
    template<class T> void put(T &now, T v, const char *key) { if (now == v) return; now = v; store(key, v); emit changed(); }
    void store(const char *key, const QVariant &v);
    bool kept, grid = false, snap = true, rulers = true, guides = true, safe = false;
    double step = 60;
};

} // namespace amvon::editor
