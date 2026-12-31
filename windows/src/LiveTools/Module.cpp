#include "Module.h"
#include "Tools.h"

namespace amvon {

class LiveToolsModule : public FeatureModule {
public:
    void activate(AppContext *context) override
    {
        tools = std::make_unique<LiveTools>(context);
        auto *t = tools.get();
        auto *ui = context->ui();
        auto page = [](const char *file) { return QUrl(QStringLiteral("qrc:/qt/qml/Amvon/LiveTools/") + QString::fromLatin1(file) + QStringLiteral(".qml")); };
        ui->add("tool", QStringLiteral("timers"), QStringLiteral("Timers"), QStringLiteral("timer"), page("TimersPanel"), 30);
        ui->add("tool", QStringLiteral("props"), QStringLiteral("Props"), QStringLiteral("seal"), page("PropsPanel"), 32);
        ui->add("tool", QStringLiteral("macros"), QStringLiteral("Macros"), QStringLiteral("bolt"), page("MacrosPanel"), 33);
        ui->add("toolbar", QStringLiteral("live-problems"), QStringLiteral("Problems"), QStringLiteral("exclamationmark.triangle"), page("ProblemBadge"), 900);
        ui->add("window", QStringLiteral("live-tools"), QStringLiteral("Live tools"), QStringLiteral("wand.and.rays"), page("ToolsWindow"), 40);
        ui->add("settings", QStringLiteral("live-tools"), QStringLiteral("Live tools"), QStringLiteral("wand.and.rays"), page("SettingsPage"), 50);
        const QString actions = QStringLiteral("Actions"), view = QStringLiteral("View");
        ui->addMenu(actions, QStringLiteral("Start all timers"), "Ctrl+T", [t] { t->startAll(); }, [t] { return t->timerCount() > 0 && !t->allRunning(); });
        ui->addMenu(actions, QStringLiteral("Stop all timers"), "Ctrl+Shift+T", [t] { t->stopAll(); }, [t] { return t->anyRunning(); });
        ui->addMenu(actions, QStringLiteral("Reset all timers"), {}, [t] { t->resetAll(); }, [t] { return t->anyMoved(); });
        ui->addMenu(actions, QStringLiteral("Change how timers look…"), {}, [t] { t->editLook(); });
        ui->addMenu(actions, QStringLiteral("Hide the timer on the screen"), {}, [context] { context->commands()->run(Command::clear(OutputLayer::Timers)); }, [context] { return context->live()->shownTimer().has_value(); });
        const std::pair<const char *, const char *> tools[] = {{"Timers", "timers"}, {"Props", "props"}, {"Macros", "macros"}};
        for (int i = 0; i < 3; ++i) {
            const QString id = QString::fromLatin1(tools[i].second);
            ui->addMenu(view, QString::fromLatin1(tools[i].first), KeyShortcut::parse(QStringLiteral("Ctrl+Shift+%1").arg(i + 4)), [ui, id] { ui->setMode(QStringLiteral("show")); ui->setTool(id); ui->openWindow(QStringLiteral("main")); });
        }
        ui->addMenu(actions, QStringLiteral("Edit live tools…"), "Ctrl+L", [ui] { ui->openWindow(QStringLiteral("live-tools")); });
        new ShortcutCenter(t);
    }
    void finish() override { if (tools) tools->settings->flush(); }
private:
    std::unique_ptr<LiveTools> tools;
};
std::unique_ptr<FeatureModule> makeLiveTools() { return std::make_unique<LiveToolsModule>(); }

} // namespace amvon
