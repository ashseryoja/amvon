#pragma once
#include "Slides.h"
#include "Core/DayTime.h"
#include "Render/FrameRenderer.h"
#include "Render/OutputView.h"
#include <QQuickWindow>

namespace amvon::tests {

/// A drawn frame, asked in units of a 1920 by 1080 slide, from the top left.
struct Pixels {
    QImage image;
    ProColor at(double x, double y) const { const auto c = image.pixelColor(qMin(image.width() - 1, int(x / 1920 * image.width())), qMin(image.height() - 1, int(y / 1080 * image.height()))); return ProColor(c); }
    /// Share of lit pixels inside a rectangle.
    double ink(const ProRect &r) const
    {
        int n = 0, all = 0;
        for (double y = r.y + 5; y < r.y + r.height; y += 10) for (double x = r.x + 5; x < r.x + r.width; x += 10) { ++all; const auto c = at(x, y); if (qMax(c.r, qMax(c.g, c.b)) > 0.4) ++n; }
        return double(n) / qMax(all, 1);
    }
};
/// One output drawn into a small picture, at any moment of its movements.
struct Bench {
    std::unique_ptr<Place> own;
    Place &place;
    LiveState &live;
    FrameRenderer frames;
    OutputView *picture;
    double now = steadySeconds();
    explicit Bench(Place *p = nullptr, bool stage = false, const QSize &size = {192, 108}) : own(p ? nullptr : new Place), place(p ? *p : *own), live(place.live), frames(size)
    {
        live.setSlideTransition({Transition::Kind::Cut, 0});
        picture = new OutputView(frames.root());
        picture->setScreen(place.screen(stage));
        picture->setSize(size);
        picture->refresh();
        pixels();
    }
    ~Bench() { delete picture; }
    /// Draws what changed and lets it set off.
    void refresh() { picture->refresh(true); pixels(); }
    void put(const ProSlide &s, const Transition &t = {Transition::Kind::Cut, 0}) { live.setSlideTransition(t); LiveSlide l; l.cueID = QStringLiteral("x"); l.slide = s; live.setSlide(l); refresh(); }
    /// Seconds after the last change.
    Pixels pixels(double after = 0) { return {frames.image(now + after)}; }
    /// Time passes.
    void wait(double seconds) { now += seconds; }
};

} // namespace amvon::tests
