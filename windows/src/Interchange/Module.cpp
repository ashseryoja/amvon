#include "Module.h"

namespace amvon {

class InterchangeModule : public FeatureModule {
public:
    void activate(AppContext *context) override { Q_UNUSED(context) }
};
std::unique_ptr<FeatureModule> makeInterchange() { return std::make_unique<InterchangeModule>(); }

} // namespace amvon
