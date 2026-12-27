#include "Module.h"

namespace amvon {

class ShowUIModule : public FeatureModule {
public:
    void activate(AppContext *context) override { context->ui()->add("mode", QStringLiteral("show"), QStringLiteral("Show"), QStringLiteral("play.rectangle"), QUrl(QStringLiteral("qrc:/qt/qml/Amvon/ShowUI/ShowMode.qml")), 0); }
};
std::unique_ptr<FeatureModule> makeShowUI() { return std::make_unique<ShowUIModule>(); }

} // namespace amvon
