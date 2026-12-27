#include "Module.h"

namespace amvon {

class EditorUIModule : public FeatureModule {
public:
    void activate(AppContext *context) override { Q_UNUSED(context) }
};
std::unique_ptr<FeatureModule> makeEditorUI() { return std::make_unique<EditorUIModule>(); }

} // namespace amvon
