#pragma once
#include "BackupPage.h"
#include "ExportPage.h"
#include "FilesPage.h"
#include "Job.h"
#include "MediaPage.h"
#include "Model.h"
#include "SourcePage.h"
#include "TextPage.h"

namespace amvon {

/// “~/Movies/a.mp4” on a Mac, “C:\Users\…” as it is elsewhere.
QString pathTitle(const QString &path);

/// The window “Import and export”. In QML: `Pages`.
class PagesModel : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Pages)
    QML_SINGLETON
    Q_PROPERTY(QString page READ page WRITE setPage NOTIFY pageChanged)
    /// [{id, title, symbol}]
    Q_PROPERTY(QVariantList pages READ pages CONSTANT)
    Q_PROPERTY(amvon::SourceModel *source READ sourceModel CONSTANT)
    Q_PROPERTY(amvon::DraftModel *draft READ draftModel CONSTANT)
    Q_PROPERTY(amvon::FilesModel *files READ filesModel CONSTANT)
    Q_PROPERTY(amvon::ExportModel *exports READ exportModel CONSTANT)
    Q_PROPERTY(amvon::MediaModel *media READ mediaModel CONSTANT)
    Q_PROPERTY(amvon::BackupModel *backups READ backupModel CONSTANT)
    /// The three ways to deal with what is already there, for `Segments`.
    Q_PROPERTY(QVariantList policies READ policies CONSTANT)
    /// Choices stored by name: [{id, value, title, help}].
    Q_PROPERTY(QVariantList pairings READ pairings CONSTANT)
    Q_PROPERTY(QVariantList slideModes READ slideModes CONSTANT)
    Q_PROPERTY(QVariantList schedules READ schedules CONSTANT)
public:
    static constexpr const char *window = "interchange";
    explicit PagesModel(InterchangeModel *model);
    ~PagesModel() override;
    static PagesModel *create(QQmlEngine *, QJSEngine *);

    InterchangeModel &model;
    BackupKeeper keeper;
    Q_INVOKABLE amvon::Job *job(const QString &page);
    /// Ends every task under way.
    void stop() { for (auto *j : std::as_const(jobs)) j->cancel(); }
    const QString &page() const { return id; }
    void setPage(const QString &v);
    /// Opens the window on a page.
    Q_INVOKABLE void open(const QString &page);
    QVariantList pages() const;
    QVariantList policies() const;
    QVariantList pairings() const;
    QVariantList slideModes() const;
    QVariantList schedules() const;
    /// Where automatic backups go, as people read it.
    Q_INVOKABLE QString folderTitle(const QString &path) const;
    Q_INVOKABLE void chooseBackupFolder();

    SourceModel source;
    DraftModel draft;
    FilesModel files;
    ExportModel exports;
    MediaModel media;
    BackupModel backups;
    SourceModel *sourceModel() { return &source; }
    DraftModel *draftModel() { return &draft; }
    FilesModel *filesModel() { return &files; }
    ExportModel *exportModel() { return &exports; }
    MediaModel *mediaModel() { return &media; }
    BackupModel *backupModel() { return &backups; }
signals:
    void pageChanged();
private:
    QHash<QString, Job *> jobs;
    QString id = QStringLiteral("propresenter");
};

} // namespace amvon
