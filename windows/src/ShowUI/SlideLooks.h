#pragma once
#include "OptionsModel.h"
#include "SlideInfo.h"
#include <QThreadPool>
#include <QTimer>
#include <atomic>

namespace amvon {

/// What is found out about the slides of a presentation in the background: their words, what does not fit, files that are missing, and their picture in the style of the screen. In QML: `Show.looks`.
class SlideLooks : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
public:
    /// What is new about a slide.
    enum Change { Words = 1, Signs = 2, Picture = 4 };
    Q_DECLARE_FLAGS(Changes, Change)

    SlideLooks(AppContext *c, const OptionsModel *o, QObject *parent = nullptr);
    ~SlideLooks() override;
    /// The slides there are now. The others are forgotten.
    void setSlides(const QList<SlideEntry> &entries);
    /// Nothing until it was found out.
    std::optional<SlideFacts> facts(const SlideInfo &i) const { const auto k = known.constFind(i.key); return k == known.constEnd() ? std::nullopt : std::optional(k->facts); }
    /// What a cell shows. While the look of a slide is worked out it stays black for a moment, rather than showing something else first.
    std::optional<ProSlide> picture(const SlideInfo &i) const;
    const std::optional<ThemeLook> &theme() const { return style; }
    const std::optional<ThemeLook> &lookOf(const SlideInfo &i) const { return i.fits && verses ? verses : style; }
    /// Lines the longest slide needs in the text view, seven at most.
    Q_INVOKABLE int mostLines(qreal width, const QFont &font) const;

    /// The style of the screen may be another one now.
    void refresh();
    /// While another program was in front, files of slides may have been moved away or brought back.
    void lookAtFiles();
    /// True while facts are being worked out: for tests and measurements.
    bool isBusy() const { return pool.activeThreadCount() > 0 || running; }
signals:
    /// By the key of the slide.
    void changed(const QHash<QString, amvon::SlideLooks::Changes> &slides);
private:
    struct Slide { int position; std::shared_ptr<const SlideInfo> info; };
    struct Known { size_t hash = 0; SlideFacts facts; };
    void collect();
    void take(const QList<std::pair<QString, Known>> &done, quint64 turn);

    AppContext *context;
    const OptionsModel *options;
    QHash<QString, Slide> slides;
    QHash<QString, Known> known;
    std::optional<ThemeLook> style, verses;
    quint64 turn = 0;
    bool running = false;
    std::shared_ptr<std::atomic_bool> stop;
    QThreadPool pool;
    QTimer styleSoon, versesSoon;
};
Q_DECLARE_OPERATORS_FOR_FLAGS(SlideLooks::Changes)

} // namespace amvon
