#include "Module.h"

namespace amvon {

class ScreensModule : public FeatureModule {
public:
    void activate(AppContext *context) override { Q_UNUSED(context) }
};
std::unique_ptr<FeatureModule> makeScreens() { return std::make_unique<ScreensModule>(); }

} // namespace amvon
