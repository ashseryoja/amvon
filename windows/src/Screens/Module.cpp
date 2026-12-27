#include "Module.h"
#include "Render/LiveValues.h"
#include "Screens/Looks/LookController.h"
#include "Screens/Outputs/OutputController.h"
#include "Screens/Outputs/OutputWindow.h"
#include "Screens/Outputs/SystemDisplays.h"
#include "Screens/Setup/Setup.h"
#include <QCoreApplication>
#include <QPointer>
#include <QTimer>

namespace amvon {

class ScreensModule : public FeatureModule {
public:
    void activate(AppContext *context) override
    {
        // Pictures for documentation and tests must never reach a real display.
        const auto arguments = QCoreApplication::arguments();
        const bool quiet = arguments.contains(QStringLiteral("--snapshot")) || arguments.contains(QStringLiteral("--menus"));
        auto *displays = new SystemDisplays(context);
        outputs = new OutputController(context, displays, context, quiet ? nullptr : std::make_unique<SystemPresenter>());
        new LookController(context, OutputController::preferences(), context);
        // A click first finishes the slide that is on air, then moves on.
        context->commands()->add([context](const Command &c) { return c.kind == Command::Kind::NextSlide && builds::advance(context->live()); });

        auto *ui = context->ui();
        auto *live = context->live();
        const QString menu = QStringLiteral("Screens");
        // With Ctrl+Alt many keyboards of Windows type characters, also with digits, so these differ from the Mac app.
        ui->addMenu(menu, QStringLiteral("Turn audience on or off"), "Ctrl+Shift+1", [live] { live->setAudienceEnabled(!live->audienceEnabled()); });
        ui->addMenu(menu, QStringLiteral("Turn stage on or off"), "Ctrl+Shift+2", [live] { live->setStageEnabled(!live->stageEnabled()); });
        ui->addMenu(menu, QStringLiteral("Turn all outputs off"), "Ctrl+Shift+0", [o = outputs] { o->turnEverythingOff(); });
        ui->addMenu(menu, QStringLiteral("Identify displays"), {}, [o = outputs] { o->identify(); });
        addSetupPages(context);

        if (quiet) return;
        QTimer::singleShot(0, context, [live] {
            const auto l = OutputController::preferences()->items();
            if (l.isEmpty()) return;
            if (l.first().turnsOnAudience) live->setAudienceEnabled(true);
            if (l.first().turnsOnStage) live->setStageEnabled(true);
        });
    }
    void finish() override { if (outputs) outputs->finish(); }
private:
    QPointer<OutputController> outputs;
};
std::unique_ptr<FeatureModule> makeScreens() { return std::make_unique<ScreensModule>(); }

} // namespace amvon
