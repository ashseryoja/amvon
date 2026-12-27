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
        ui->add("toolbar", QStringLiteral("quickStyle"), QStringLiteral("Quick text style"), QStringLiteral("textformat.alt"), page("QuickStyleButton"), 20);
        ui->add("window", QStringLiteral("themes"), QStringLiteral("Themes"), QStringLiteral("paintpalette"), page("ThemeWindow"), 30);
        ui->addMenu(QStringLiteral("Window"), QStringLiteral("Themes"), {}, [ui] { ui->openWindow(QStringLiteral("themes")); });
        focus = std::make_unique<editor::EditorFocus>(context);
    }
private:
    std::unique_ptr<editor::EditorFocus> focus;
};
std::unique_ptr<FeatureModule> makeEditorUI() { return std::make_unique<EditorUIModule>(); }

} // namespace amvon
