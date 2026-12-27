#include "Module.h"
#include "Screens/Looks/LookController.h"
#include "Screens/Outputs/OutputController.h"
#include "Screens/Setup/Setup.h"

namespace amvon {

class ScreensModule : public FeatureModule {
public:
    // First version, for the setup pages alone: session win-outputs brings the displays, windows, signals and the rest of the menu.
    void activate(AppContext *context) override
    {
        new OutputController(context, nullptr, context);
        new LookController(context, OutputController::preferences(), context);
        addSetupPages(context);
    }
};
std::unique_ptr<FeatureModule> makeScreens() { return std::make_unique<ScreensModule>(); }

} // namespace amvon
