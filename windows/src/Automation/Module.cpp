#include "Module.h"
#include "AutomationModel.h"

namespace amvon {

/// Control from outside and over time: network, MIDI, OSC, calendar, timelines and timecode.
class AutomationModule : public FeatureModule {
public:
    void activate(AppContext *context) override
    {
        model = std::make_unique<AutomationModel>(context);
        auto *ui = context->ui();
        auto page = [](const char *file) { return QUrl(QStringLiteral("qrc:/qt/qml/Amvon/Automation/") + QString::fromLatin1(file) + QStringLiteral(".qml")); };
        ui->add("window", QStringLiteral("timeline"), QStringLiteral("Timeline"), QStringLiteral("timeline.selection"), page("TimelineWindow"), 60);
        ui->add("window", QStringLiteral("calendar"), QStringLiteral("Calendar"), QStringLiteral("calendar"), page("CalendarWindow"), 61);
        ui->add("window", QStringLiteral("timecode"), QStringLiteral("Timecode"), QStringLiteral("clock.badge.checkmark"), page("TimecodeWindow"), 62);
        ui->add("settings", QStringLiteral("network"), QStringLiteral("Network"), QStringLiteral("network"), page("NetworkSettings"), 70);
        ui->add("settings", QStringLiteral("midi"), QStringLiteral("MIDI"), QStringLiteral("pianokeys"), page("MidiSettings"), 71);
        ui->add("settings", QStringLiteral("osc"), QStringLiteral("OSC"), QStringLiteral("slider.horizontal.3"), page("OscSettings"), 72);
        const QString window = QStringLiteral("Window");
        ui->addMenu(window, QStringLiteral("Timeline"), "Ctrl+Shift+7", [ui] { ui->openWindow(QStringLiteral("timeline")); });
        ui->addMenu(window, QStringLiteral("Calendar"), "Ctrl+Shift+8", [ui] { ui->openWindow(QStringLiteral("calendar")); });
        ui->addMenu(window, QStringLiteral("Timecode"), "Ctrl+Shift+9", [ui] { ui->openWindow(QStringLiteral("timecode")); });
    }
    void finish() override { if (model) model->finish(); }
private:
    std::unique_ptr<AutomationModel> model;
};
std::unique_ptr<FeatureModule> makeAutomation() { return std::make_unique<AutomationModule>(); }

} // namespace amvon
