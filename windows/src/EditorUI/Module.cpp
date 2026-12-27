#include "Module.h"
#include "Commands.h"
#include "QuickEdit.h"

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
        quick = std::make_unique<editor::QuickEdit>(context);
        windows = std::make_unique<editor::SlideWindows>(context);
        context->quickEdit = [this](const QString &cue, PresentationDocument *d, const QRectF &place, const QRectF &room, QQuickWindow *w) { quick->open(cue, d, place, room, w); };
        context->editSlide = [this](const QString &title, const ProSlide &slide, std::function<void(const ProSlide &)> save) { windows->open(title, slide, std::move(save)); };
    }
private:
    std::unique_ptr<editor::QuickEdit> quick;
    std::unique_ptr<editor::SlideWindows> windows;
    std::unique_ptr<editor::EditorFocus> focus;
};
std::unique_ptr<FeatureModule> makeEditorUI() { return std::make_unique<EditorUIModule>(); }

} // namespace amvon
