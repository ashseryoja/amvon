#pragma once
#include "Core/Feature.h"
#include <QElapsedTimer>
#include <QTimer>

namespace amvon {

/// Moves on by itself after the time a slide asks for. The main slide and announcements run independently.
class AutoAdvance : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(bool isRunning READ isRunning NOTIFY changed)
    Q_PROPERTY(bool isPaused READ isPaused WRITE setPaused NOTIFY changed)
    /// Whole seconds until the next slide.
    Q_PROPERTY(int left READ left NOTIFY leftChanged)
public:
    struct Run { QUuid stamp; double seconds = 0; ProAdvance::Target target = ProAdvance::Target::Next; };
    explicit AutoAdvance(AppContext *c, QObject *parent = nullptr);
    const std::optional<Run> &run(bool announcement) const { return sides[announcement].run; }
    bool isRunning() const { return sides[0].run || sides[1].run; }
    bool isPaused() const { return paused; }
    /// Stops the clock; switching back on starts the current slide's time again.
    void setPaused(bool v);
    int left() const;
    void fire(bool announcement);
signals:
    void changed();
    void leftChanged();
private:
    struct Side { std::optional<Run> run; QUuid seen; QTimer timer; };
    void cancel(bool side);
    void start(const std::optional<LiveSlide> &s, bool side);
    void count();
    AppContext *context;
    Side sides[2];
    QTimer clock;
    bool paused = false;
};

} // namespace amvon
