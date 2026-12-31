#include "Module.h"
#include "Interface/BibleLook.h"
#include "Interface/BibleModel.h"
#include "Interchange/Interface/BibleFields.h"
#include "Interface/Pages.h"
#include "Shell.h"
#include "Core/Documents.h"
#include "Files/Documents.h"
#include "Render/SlideRenderer.h"
#include <QQmlEngine>
#include <QQuickAsyncImageProvider>
#include <QTimer>

namespace amvon {

namespace {
/// “image://interchange-file/<path>”
class FilePictures : public QQuickAsyncImageProvider {
    class Answer : public QQuickImageResponse {
    public:
        QImage image;
        QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(image); }
        QString errorString() const override { return image.isNull() ? QStringLiteral("no picture") : QString(); }
    };
public:
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &size) override
    {
        auto *a = new Answer;
        work::start([a, path = QUrl::fromPercentEncoding(id.toUtf8()), size] { a->image = shell::picture(path, size.isValid() ? size : QSize(128, 72)); emit a->finished(); });
        return a;
    }
};
}

/// Everything that comes into the workspace or leaves it: ProPresenter, texts, documents, bundles, Bibles, missing media, backups.
class InterchangeModule : public FeatureModule {
public:
    void activate(AppContext *context) override
    {
        model = std::make_unique<InterchangeModel>(context);
        auto *m = model.get();
        auto *ui = context->ui();
        ImageCache::shared().documentPage = [](const QString &path) { try { return PdfPages::open(path)->page(0, 2160); } catch (const std::exception &) { return QImage(); } };
        auto page = [](const char *file) { return QUrl(QStringLiteral("qrc:/qt/qml/Amvon/Interchange/") + QString::fromLatin1(file) + QStringLiteral(".qml")); };
        ui->add("mode", BibleModel::mode, QStringLiteral("Bible"), QStringLiteral("book.closed"), page("BiblePage"), 3);
        ui->add("window", PagesModel::window, QStringLiteral("Import and export"), QStringLiteral("arrow.left.arrow.right"), page("InterchangeWindow"), 90);
        ui->add("settings", QStringLiteral("interchange"), QStringLiteral("Import and backups"), QStringLiteral("arrow.left.arrow.right"), page("InterchangeSettings"), 80);
        if (auto *engine = qobject_cast<QQmlEngine *>(context->property("engine").value<QObject *>())) engine->addImageProvider(QStringLiteral("interchange-file"), new FilePictures);
        ui->finders[BibleModel::mode] = [m] { m->bible->fields->focus(BibleFields::Entry::Words); };
        ui->addMenu(QStringLiteral("Edit"), QStringLiteral("Select Bible verses"), "Ctrl+Shift+A", [ui, m] {
            const bool here = ui->mode() == BibleModel::mode;
            ui->setMode(BibleModel::mode);
            m->bible->gather(!here || !m->bible->isGathering());
        });
        pages = std::make_unique<PagesModel>(m);
        auto *p = pages.get();
        const QString file = QStringLiteral("File");
        ui->addMenu(file, QStringLiteral("Import from ProPresenter…"), {}, [p] { p->open(QStringLiteral("propresenter")); });
        ui->addMenu(file, QStringLiteral("New from pasted text…"), "Ctrl+Shift+V", [p] { p->open(QStringLiteral("text")); });
        ui->addMenu(file, QStringLiteral("Import files…"), "Ctrl+Shift+I", [p] { p->open(QStringLiteral("files")); if (p->files.count() == 0) p->files.choose(); });
        ui->addMenu(file, QStringLiteral("Export presentation…"), "Ctrl+Shift+E", [p] { p->exports.begin(false); });
        ui->addMenu(file, QStringLiteral("Export playlist…"), {}, [p] { p->exports.begin(true); });
        ui->addMenu(file, QStringLiteral("Find missing media…"), {}, [p] { p->open(QStringLiteral("media")); });
        ui->addMenu(file, QStringLiteral("Back up now"), {}, [p] { p->open(QStringLiteral("backups")); p->backups.makeNow(); });
        ui->addMenu(file, QStringLiteral("Restore from backup…"), {}, [p] { p->open(QStringLiteral("backups")); });
        if (launch::option("--snapshot").isEmpty()) p->keeper.start();
        // The text is read before anyone asks for it.
        if (launch::option("--snapshot").isEmpty()) QTimer::singleShot(2000, m, [m] { m->bible->start(); });
    }
    void finish() override
    {
        if (!model) return;
        model->bible->look->flush();
        model->settings.flush();
        model->shelf.list.flush();
        pages->stop();
        work::waitForAll();
        // Windows look at both until the last moment, so they go after them.
        if (auto *engine = model->context->property("engine").value<QObject *>()) QObject::connect(engine, &QObject::destroyed, [m = model.release(), p = pages.release()] { delete p; delete m; });
        else { pages.reset(); model.reset(); }
    }
private:
    std::unique_ptr<InterchangeModel> model;
    std::unique_ptr<PagesModel> pages;
};
std::unique_ptr<FeatureModule> makeInterchange() { return std::make_unique<InterchangeModule>(); }

} // namespace amvon
