#include "Module.h"
#include "Commands.h"

namespace amvon {

class EditorUIModule : public FeatureModule {
public:
    void activate(AppContext *context) override
    {
        auto *ui = context->ui();
        const auto page = [](const char *name) { return QUrl(QStringLiteral("qrc:/qt/qml/Amvon/EditorUI/%1.qml").arg(QLatin1String(name))); };
        ui->add("mode", QStringLiteral("edit"), QStringLiteral("Edit"), QStringLiteral("square.and.pencil"), page("EditMode"), 2);
        focus = std::make_unique<editor::EditorFocus>(context);
    }
private:
    std::unique_ptr<editor::EditorFocus> focus;
};
std::unique_ptr<FeatureModule> makeEditorUI() { return std::make_unique<EditorUIModule>(); }

} // namespace amvon
