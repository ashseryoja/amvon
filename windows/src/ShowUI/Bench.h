#pragma once
#include "ShowModel.h"
#include <QElapsedTimer>

namespace amvon {

/// AMVON_BENCH=1: scrolls the open presentation and steps through it, without a video and with one, and prints how long the main thread was busy at a time and how evenly frames came. Then the program ends.
/// Meant for the optimised build with a workspace of its own: AMVON_BENCH=1 AMVON_SILENT=1 AMVON_WORKSPACE=<folder> Amvon --open <song>
class Bench : public QObject {
    Q_OBJECT
public:
    explicit Bench(ShowModel *m);
    /// Where the page stands after so many seconds: down and up again at about seven rows a second.
    static double place(double seconds, double room) { if (room <= 0) return 0; const double k = std::fmod(seconds * 1400, 2 * room); return k < room ? k : 2 * room - k; }
    static QQuickItem *board(QQuickItem *root);
    static double room(const QQuickItem *board);
    struct Times { QList<double> all; void add(double ms) { all.append(ms); } QString text(const QString &name, double wall = 0) const; };
private:
    struct Part { QString name; double seconds; std::function<void()> begin; std::function<void(double)> frame; };
    void next();
    ShowModel *model;
    QList<Part> parts;
    std::optional<Part> now;
    QElapsedTimer clock, busy, since;
    Times stretches, frames;
};

} // namespace amvon
