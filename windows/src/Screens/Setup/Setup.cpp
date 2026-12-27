#include "Setup.h"
#include "ScreensModel.h"
#include <QCoreApplication>

namespace amvon {

using setup::ScreensModel;

static QString argument(const char *name)
{
    const auto l = QCoreApplication::arguments();
    const auto i = l.indexOf(QLatin1String(name));
    return i >= 0 ? l.value(i + 1) : QString();
}
void addSetupPages(AppContext *context)
{
    auto *outputs = OutputController::instance();
    auto *looks = LookController::instance();
    if (!outputs || !looks) { qWarning("Amvon: the setup pages need the outputs and the Looks first"); return; }
    auto *m = new ScreensModel(context, outputs, looks, OutputController::preferences(), context);
    if (const auto s = argument("--section"); QStringList{"screens", "looks", "stage", "masks"}.contains(s)) m->setSection(s);
    if (const auto t = argument("--output"); QStringList{"hardware", "colour", "corners", "alpha"}.contains(t)) m->screens()->setTab(t);
    outputs->needsSetup = [m] { m->open(QStringLiteral("screens")); };

    auto *ui = context->ui();
    const QString menu = QStringLiteral("Screens"), folder = QStringLiteral("qrc:/qt/qml/Amvon/Screens/");
    ui->add("window", QStringLiteral("screens"), QStringLiteral("Screens"), QStringLiteral("display.2"), QUrl(folder + QStringLiteral("ScreensWindow.qml")), 10);
    ui->add("toolbar", QStringLiteral("look"), QStringLiteral("Look"), QStringLiteral("square.3.layers.3d"), QUrl(folder + QStringLiteral("LookPicker.qml")), 50);
    ui->add("settings", QStringLiteral("screens"), QStringLiteral("Screens"), QStringLiteral("display.2"), QUrl(folder + QStringLiteral("ScreensSettings.qml")), 30);
    // Ctrl+Alt with a letter types a character on many keyboards of Windows, so these differ from the Mac app.
    ui->addMenu(menu, QStringLiteral("Configure screens…"), "Ctrl+Shift+D", [m] { m->open(QStringLiteral("screens")); });
    ui->addMenu(menu, QStringLiteral("Edit Looks…"), "Ctrl+Shift+L", [m] { m->open(QStringLiteral("looks")); });
    ui->addMenu(menu, QStringLiteral("Edit stage layouts…"), {}, [m] { m->open(QStringLiteral("stage")); });
    ui->addMenu(menu, QStringLiteral("Edit masks…"), {}, [m] { m->open(QStringLiteral("masks")); });
    // Looks by number, made anew when the list changes.
    const auto byNumber = [context, looks] {
        QList<UIRegistry::Item> l;
        for (const auto &x : looks->presets().mid(0, 9)) l.append({QStringLiteral("Use Look “%1”").arg(x.name), KeyShortcut::parse(QStringLiteral("Ctrl+Alt+Shift+%1").arg(l.size() + 1)), [looks, id = x.id] { looks->use(id); }, {}});
        context->ui()->setMenu(QStringLiteral("Screens"), QStringLiteral("looks"), l);
    };
    QObject::connect(&context->workspace()->looks, &StoreBase::changed, m, byNumber);
    byNumber();
}

} // namespace amvon
