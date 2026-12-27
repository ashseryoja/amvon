#include "Module.h"

namespace amvon {

class LiveToolsModule : public FeatureModule {
public:
    void activate(AppContext *context) override { Q_UNUSED(context) }
};
std::unique_ptr<FeatureModule> makeLiveTools() { return std::make_unique<LiveToolsModule>(); }

} // namespace amvon
