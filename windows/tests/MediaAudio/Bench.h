#pragma once
#include "MediaAudio/Engine/MediaEngine.h"
#include "Core/Desktop.h"
#include "Support.h"
#include <QTemporaryDir>

namespace amvon::tests {

/// A workspace of its own with the engine in it.
struct Bench {
    QTemporaryDir folder;
    std::unique_ptr<Workspace> workspace = std::make_unique<Workspace>(files::standard(folder.filePath(QStringLiteral("Workspace"))));
    std::unique_ptr<AppContext> context = std::make_unique<AppContext>(workspace.get());
    std::unique_ptr<MediaEngine> engine = std::make_unique<MediaEngine>(context.get(), true, folder.filePath(QStringLiteral("Cache")));
    MediaLibrary &library = engine->library;
    LiveState &live = *context->live();
    Bench()
    {
        context->mediaSurfaces = engine.get(); context->playback = engine.get(); context->sound = &engine->mixer;
        // Tests are over sooner with short fades; those that measure fades set their own.
        live.setMediaTransition({Transition::Kind::Dissolve, 0.2});
        engine->settings.edit([](auto &s) { s.crossfade = 0.2; s.fadeOut = 0.2; });
    }
    ~Bench() { engine->finish(); context->mediaSurfaces = nullptr; context->playback = nullptr; context->sound = nullptr; desktop::answer = {}; engine.reset(); context.reset(); workspace.reset(); }
    QString file(const QString &name) const { return files::standard(folder.filePath(QStringLiteral("Files/") + name)); }
    MediaItem item(const QString &path, MediaItem::Kind k = MediaItem::Kind::Video, const std::function<void(MediaItem &)> &change = {}) const { MediaItem i(QFileInfo(path).completeBaseName(), path, k); if (change) change(i); return i; }
    QUuid bin(const QList<MediaItem> &items, bool audio = false) { const auto id = library.addPlaylist(QStringLiteral("List"), audio); library.changePlaylist(id, [&](MediaPlaylist &p) { p.items = items; }); return id; }
    /// A video of one colour. Every length and colour is made once for all tests of a program.
    QString clip(const QString &name, double seconds, const QColor &c = QColor(230, 20, 20), bool sound = false)
    {
        static QTemporaryDir made;
        const QString one = made.filePath(QStringLiteral("%1-%2-%3.mp4").arg(seconds).arg(c.name().mid(1)).arg(sound)), to = file(name);
        if (!QFileInfo::exists(one)) make::clip(one, seconds, [c](double) { return c; }, sound ? std::function<double(double)>([](double t) { return 0.4 * std::sin(t * 440 * 2 * M_PI); }) : std::function<double(double)>());
        QDir().mkpath(QFileInfo(to).path());
        QFile::copy(one, to);
        return to;
    }
    QString tone(const QString &name, double seconds, double hertz = 440, double loud = 0.5) { const QString p = file(name); make::tone(p, seconds, hertz, loud); return p; }
    std::optional<QString> now() const { return live.media() ? std::optional(live.media()->item.name) : std::nullopt; }
    std::optional<QString> track() const { return live.audio() ? std::optional(live.audio()->item.name) : std::nullopt; }
    std::shared_ptr<MediaPlayback> start(const MediaItem &i)
    {
        engine->play(i);
        const bool a = i.kind == MediaItem::Kind::Audio;
        const auto p = [&] { return a ? engine->sound() : engine->picture(); };
        return soon([&] { return p() && p()->item().id == i.id && p()->phase() == MediaPlayback::Phase::Playing; }) ? p() : nullptr;
    }
};
/// The colour in the middle of what a feed shows.
inline QColor colour(const std::shared_ptr<SurfaceFeed> &f) { const QImage i = f ? f->shown() : QImage(); return i.isNull() ? QColor() : i.pixelColor(i.width() / 2, i.height() / 2); }

} // namespace amvon::tests
