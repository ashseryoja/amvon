#include "Module.h"
#include "Interface/BibleLook.h"
#include "Interface/BibleModel.h"
#include <QTimer>

namespace amvon {

/// Everything that comes into the workspace or leaves it: ProPresenter, texts, documents, bundles, Bibles, missing media, backups.
class InterchangeModule : public FeatureModule {
public:
    void activate(AppContext *context) override
    {
        model = std::make_unique<InterchangeModel>(context);
        auto *m = model.get();
        auto *ui = context->ui();
        auto page = [](const char *file) { return QUrl(QStringLiteral("qrc:/qt/qml/Amvon/Interchange/") + QString::fromLatin1(file) + QStringLiteral(".qml")); };
        ui->add("mode", BibleModel::mode, QStringLiteral("Bible"), QStringLiteral("book.closed"), page("BiblePage"), 3);
        ui->finders[BibleModel::mode] = [m] { m->bible->focus(BibleModel::Entry::Words); };
        ui->addMenu(QStringLiteral("Edit"), QStringLiteral("Select Bible verses"), "Ctrl+Shift+A", [ui, m] {
            const bool here = ui->mode() == BibleModel::mode;
            ui->setMode(BibleModel::mode);
            m->bible->gather(!here || !m->bible->isGathering());
        });
        // The text is read before anyone asks for it.
        if (launch::option("--snapshot").isEmpty()) QTimer::singleShot(2000, m, [m] { m->bible->start(); });
    }
    void finish() override
    {
        if (!model) return;
        model->bible->look->flush();
        model->settings.flush();
        model->shelf.list.flush();
        work::waitForAll();
        // Windows look at it until the last moment, so it goes after them.
        if (auto *engine = model->context->property("engine").value<QObject *>()) QObject::connect(engine, &QObject::destroyed, [m = model.release()] { delete m; });
        else model.reset();
    }
private:
    std::unique_ptr<InterchangeModel> model;
};
std::unique_ptr<FeatureModule> makeInterchange() { return std::make_unique<InterchangeModule>(); }

} // namespace amvon
