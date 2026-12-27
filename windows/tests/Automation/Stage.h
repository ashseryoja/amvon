#pragma once
#include "Core/Feature.h"
#include "Core/SlideActions.h"
#include "Render/RichText.h"
#include "Tests.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace amvon {

/// A workspace of its own in a temporary folder.
struct Stage {
    QTemporaryDir folder;
    std::unique_ptr<Workspace> workspace;
    std::unique_ptr<AppContext> context;
    explicit Stage(const QString &root = {}) : workspace(std::make_unique<Workspace>(root.isEmpty() ? files::standard(QFileInfo(folder.path()).canonicalFilePath()) : root)), context(std::make_unique<AppContext>(workspace.get())) {}
    AppContext *c() const { return context.get(); }
    LiveState *live() const { return context->live(); }

    static ProCue cue(const QString &words, const ProColor &ground = ProColor::black())
    {
        TextStyle s;
        s.character.size = 90;
        auto cue = ProCue::blank({1920, 1080});
        auto slide = *cue.slide();
        ProElement e(QStringLiteral("Text"), ProRect{120, 240, 1680, 600});
        RichText(words, s).store(e);
        slide.setElements({e});
        slide.setDrawsBackground(true);
        slide.setBackground(ground);
        cue.setSlide(slide);
        return cue;
    }
    /// A presentation with one group of slides, open in the program.
    PresentationDocument *sample(const QStringList &words = {QStringLiteral("First words"), QStringLiteral("Second words"), QStringLiteral("Third words")}, const QString &name = QStringLiteral("Sample"))
    {
        QString error;
        auto *d = context->documents()->create(name, workspace->libraries().first(), &error);
        if (!d) qFatal("%s", qPrintable(error));
        d->edit(QStringLiteral("Fill"), [&](ProPresentation &p) {
            p.cues.clear();
            QStringList ids;
            for (const auto &w : words) { p.cues.append(cue(w)); ids.append(p.cues.last().id()); }
            p.groups[0].setCueIDs(ids);
        });
        d->save();
        workspace->reloadLibraries();
        context->documents()->setCurrent(d);
        return d;
    }
};

/// Lets events run until something is so. False when it takes too long.
template<class F> bool until(F what, int ms = 5000)
{
    QElapsedTimer t;
    t.start();
    while (!what()) {
        if (t.elapsed() > ms) return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QThread::usleep(300);
    }
    return true;
}

/// Plays nothing and remembers what it was asked.
struct Deck : PlaybackController {
    QList<PlaybackAction> done;
    std::optional<PlaybackStatus> status = PlaybackStatus{0, 100, true};
    std::optional<PlaybackStatus> playback(OutputLayer l) const override { return l == OutputLayer::Audio ? status : std::nullopt; }
    bool perform(const PlaybackAction &a, OutputLayer) override { done.append(a); return true; }
};
/// A command that leaves a trace and needs nothing set up: it shows the prop called this.
inline QUuid signID(const QString &name) { return QUuid::createUuidV5(QUuid(), name); }
inline Command sign(const QString &name) { return Command::prop(signID(name), true); }

} // namespace amvon
