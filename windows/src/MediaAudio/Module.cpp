#include "Module.h"

namespace amvon {

class MediaAudioModule : public FeatureModule {
public:
    void activate(AppContext *context) override { Q_UNUSED(context) }
};
std::unique_ptr<FeatureModule> makeMediaAudio() { return std::make_unique<MediaAudioModule>(); }

} // namespace amvon
