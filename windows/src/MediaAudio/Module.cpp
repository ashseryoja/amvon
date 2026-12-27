#include "Module.h"
#include "Engine/MediaEngine.h"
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
    }
    void finish() override
    {
        if (!engine) return;
        engine->finish();
        auto *c = engine->context;
        c->mediaSurfaces = nullptr; c->playback = nullptr; c->sound = nullptr;
    }
private:
    std::unique_ptr<MediaEngine> engine;
};
std::unique_ptr<FeatureModule> makeMediaAudio() { return std::make_unique<MediaAudioModule>(); }

} // namespace amvon
