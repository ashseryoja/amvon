#include "Module.h"

namespace amvon {

class AutomationModule : public FeatureModule {
public:
    void activate(AppContext *context) override { Q_UNUSED(context) }
};
std::unique_ptr<FeatureModule> makeAutomation() { return std::make_unique<AutomationModule>(); }

} // namespace amvon
