#include "Module.h"
#include "Engine/MediaEngine.h"
#include "Interface/Desk.h"
#include "Render/SlideRenderer.h"
#include <QCoreApplication>

namespace amvon {

class MediaAudioModule : public FeatureModule {
public:
    void activate(AppContext *context) override
    {
        // Snapshots and checks run beside the user's work: no sound then.
        const bool silent = qEnvironmentVariableIsSet("AMVON_SILENT") || QCoreApplication::arguments().contains(QStringLiteral("--snapshot"));
        engine = std::make_unique<MediaEngine>(context, silent);
        context->mediaSurfaces = engine.get(); context->playback = engine.get(); context->sound = &engine->mixer;
        ImageCache::shared().videoFrame = &MediaCatalog::videoFrame;
        desk = std::make_unique<mediaui::MediaDesk>(engine.get());
        views(context->ui());
        menus(context->ui());
    }
    void finish() override
    {
        if (!engine) return;
        engine->finish();
        auto *c = engine->context;
        c->mediaSurfaces = nullptr; c->playback = nullptr; c->sound = nullptr;
    }
    ~MediaAudioModule() override
    {
        // The windows go after the modules, and their pages look at this until the end.
        auto *pages = engine ? qvariant_cast<QObject *>(engine->context->property("engine")) : nullptr;
        if (!pages) return;
        struct Kept { std::unique_ptr<MediaEngine> engine; std::unique_ptr<mediaui::MediaDesk> desk; };
        const auto kept = std::make_shared<Kept>(Kept{std::move(engine), std::move(desk)});
        QObject::connect(pages, &QObject::destroyed, [kept] { kept->desk.reset(); kept->engine.reset(); });
    }
private:
    static void views(UIRegistry *ui)
    {
        const auto view = [](const char *name) { return QUrl(QStringLiteral("qrc:/qt/qml/Amvon/MediaAudio/%1.qml").arg(QLatin1String(name))); };
        ui->add("mode", QStringLiteral("browser"), QStringLiteral("Browser"), QStringLiteral("globe"), view("BrowserPage"), 100);
        ui->add("center", QStringLiteral("browser"), QStringLiteral("Browser"), QStringLiteral("globe"), view("BrowserButton"), 10);
        ui->add("bottom", QStringLiteral("media"), QStringLiteral("Media"), QStringLiteral("photo.on.rectangle"), view("MediaBin"), 10);
        ui->add("transport", QStringLiteral("transport"), QStringLiteral("Playback"), QStringLiteral("play"), view("TransportPanel"), 10);
        ui->add("tray", QStringLiteral("playing"), QStringLiteral("Playback"), QStringLiteral("play"), view("NowPlaying"), 20);
        ui->add("tool", QStringLiteral("audio"), QStringLiteral("Audio"), QStringLiteral("music.note"), view("AudioBin"), 10);
        ui->add("tool", QStringLiteral("dj"), QStringLiteral("DJ"), QStringLiteral("headphones"), view("DJPanel"), 15);
        ui->add("window", QStringLiteral("media-inspector"), QStringLiteral("Media inspector"), QStringLiteral("slider.horizontal.below.rectangle"), view("MediaInspector"), 60);
        ui->add("settings", QStringLiteral("audio"), QStringLiteral("Audio"), QStringLiteral("speaker.wave.2"), view("AudioSettings"), 30);
        ui->add("settings", QStringLiteral("media"), QStringLiteral("Media"), QStringLiteral("photo.on.rectangle"), view("MediaSettings"), 31);
        ui->add("settings", QStringLiteral("recording"), QStringLiteral("Recording"), QStringLiteral("record.circle"), view("RecordingSettings"), 32);
    }
    void menus(UIRegistry *ui)
    {
        using K = PlaybackAction::Kind;
        auto *e = engine.get();
        auto *d = desk.get();
        const QString menu = QStringLiteral("Media");
        const auto add = [&](const QString &title, const KeyShortcut &key, std::function<void()> f) { ui->addMenu(menu, title, key, std::move(f)); };
        static constexpr auto media = OutputLayer::Media, audio = OutputLayer::Audio;
        add(QStringLiteral("Play or pause media"), "Ctrl+P", [e] { e->perform({K::Toggle}, media); });
        add(QStringLiteral("Jump back in media"), "Ctrl+J", [e] { e->perform({K::Skip, -e->settings.value().jump}, media); });
        add(QStringLiteral("Jump forward in media"), "Ctrl+K", [e] { e->perform({K::Skip, e->settings.value().jump}, media); });
        add(QStringLiteral("Last 30 seconds of media"), "Ctrl+End", [e] { e->jumpToLast(30, media); });
        add(QStringLiteral("Next marker in media"), "Ctrl+;", [e] { e->jumpToNextMarker(media); });
        add(QStringLiteral("Go back to the media before"), "Ctrl+Shift+B", [e] { if (!e->announcements.back().isEmpty()) e->goBack(OutputLayer::Announcements); else if (!e->video.back().isEmpty()) e->goBack(media); });
        add(QStringLiteral("-"), {}, {});
        add(QStringLiteral("Show the web page on screen or take it off"), "Ctrl+Shift+W", [e] { e->browser->toggle(); });
        add(QStringLiteral("Play or pause the web video"), {}, [e] { e->perform({K::Toggle}, OutputLayer::VideoInput); });
        add(QStringLiteral("-"), {}, {});
        add(QStringLiteral("Play or pause audio"), "Ctrl+Shift+P", [e] { e->perform({K::Toggle}, audio); });
        add(QStringLiteral("Previous track"), "Ctrl+Shift+J", [e] { e->step(-1, audio); });
        add(QStringLiteral("Next track"), "Ctrl+Shift+K", [e] { e->step(1, audio); });
        add(QStringLiteral("Last 30 seconds of audio"), "Ctrl+Shift+End", [e] { e->jumpToLast(30, audio); });
        add(QStringLiteral("Next marker in audio"), "Ctrl+Shift+;", [e] { e->jumpToNextMarker(audio); });
        add(QStringLiteral("-"), {}, {});
        add(QStringLiteral("Edit selected media…"), "Ctrl+Shift+M", [d] { d->editSelected(); });
        add(QStringLiteral("Show or hide the list of playlists"), "Ctrl+\\", [e] { e->settings.edit([](MediaSettings &s) { s.hidesLists = !s.hidesLists; }); });
        add(QStringLiteral("Find missing files…"), {}, [e] { e->locateAll(); });
        add(QStringLiteral("Start or stop recording"), "Ctrl+Shift+R", [e] { e->context->commands()->run(Command::record(e->recorder->phase() != Recorder::Phase::Recording)); });
    }
    std::unique_ptr<MediaEngine> engine;
    std::unique_ptr<mediaui::MediaDesk> desk;
};
std::unique_ptr<FeatureModule> makeMediaAudio() { return std::make_unique<MediaAudioModule>(); }

} // namespace amvon
