#pragma once
#include "Core/RowList.h"
#include "Interchange/Backup.h"
#include "Interchange/Files/FileImport.h"
#include "Interchange/Media/Relink.h"
#include "Interchange/ProPresenter/Import.h"
#include "Job.h"
#include "Model.h"
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>

namespace amvon {

class PagesModel;

/// The page “From ProPresenter”: a workspace of it, what is in it, and what of that is wanted.
class SourceModel : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    /// [{name, root}]
    Q_PROPERTY(QVariantList sources READ sources NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(bool ready READ isReady NOTIFY changed)
    Q_PROPERTY(QString problem READ problemText NOTIFY changed)
    /// [{name, count}] and [{id, title, symbol, count}]
    Q_PROPERTY(QVariantList libraries READ libraries NOTIFY changed)
    Q_PROPERTY(QVariantList parts READ parts NOTIFY changed)
    Q_PROPERTY(QString nothing READ nothing NOTIFY changed)
    Q_PROPERTY(QStringList chosenLibraries READ chosenLibraries NOTIFY optionsChanged)
    Q_PROPERTY(QList<int> chosenParts READ chosenParts NOTIFY optionsChanged)
    Q_PROPERTY(int policy READ policy WRITE setPolicy NOTIFY optionsChanged)
    Q_PROPERTY(QString policyHelp READ policyHelp NOTIFY optionsChanged)
    /// Empty when there is nothing to ask.
    Q_PROPERTY(QString media READ media NOTIFY changed)
    Q_PROPERTY(QString macros READ macros NOTIFY changed)
    Q_PROPERTY(bool hasLooks READ hasLooks NOTIFY changed)
    Q_PROPERTY(bool copiesMedia READ copiesMedia WRITE setCopiesMedia NOTIFY optionsChanged)
    Q_PROPERTY(bool usesLiveLook READ usesLiveLook WRITE setUsesLiveLook NOTIFY optionsChanged)
    Q_PROPERTY(bool createsMacros READ createsMacros WRITE setCreatesMacros NOTIFY optionsChanged)
    Q_PROPERTY(QString note READ note NOTIFY changed)
public:
    explicit SourceModel(PagesModel *p) : pages(p) {}
    /// Looks in the usual places, once.
    Q_INVOKABLE void find();
    Q_INVOKABLE void choose();
    Q_INVOKABLE void use(const QString &root);
    Q_INVOKABLE void toggleLibrary(const QString &name);
    Q_INVOKABLE void togglePart(int id);
    Q_INVOKABLE void start();

    QVariantList sources() const;
    QString name() const { return source ? source->name() : QString(); }
    bool isReady() const { return inventory.has_value(); }
    const QString &problemText() const { return problem; }
    QVariantList libraries() const;
    QVariantList parts() const;
    QString nothing() const;
    QStringList chosenLibraries() const { return options.libraries ? QStringList(options.libraries->cbegin(), options.libraries->cend()) : QStringList(); }
    QList<int> chosenParts() const { QList<int> l; for (const auto c : options.categories) l.append(int(c)); return l; }
    int policy() const { return int(options.policy); }
    void setPolicy(int v) { options.policy = ConflictPolicy(v); emit optionsChanged(); }
    QString policyHelp() const { return help(options.policy); }
    QString media() const;
    QString macros() const;
    bool hasLooks() const { return inventory && inventory->counts.value(propresenter::Category::Looks) > 0; }
    bool copiesMedia() const { return options.copiesMedia; }
    void setCopiesMedia(bool v) { options.copiesMedia = v; emit optionsChanged(); }
    bool usesLiveLook() const { return options.usesLiveLook; }
    void setUsesLiveLook(bool v) { options.usesLiveLook = v; emit optionsChanged(); }
    bool createsMacros() const { return options.createsMissingMacros; }
    void setCreatesMacros(bool v) { options.createsMissingMacros = v; emit optionsChanged(); }
    QString note() const;
    propresenter::Options options;
signals:
    void changed();
    void optionsChanged();
private:
    int count(propresenter::Category c) const;
    void read();
    PagesModel *const pages;
    QList<propresenter::Source> all;
    std::optional<propresenter::Source> source;
    std::optional<propresenter::Inventory> inventory;
    QString problem;
    bool looked = false;
};

/// The page “Paste text”: text being turned into slides. What was entered stays while the user looks at another page.
class DraftModel : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QString title MEMBER title NOTIFY changed)
    Q_PROPERTY(QString text MEMBER text NOTIFY changed)
    Q_PROPERTY(QString second MEMBER second NOTIFY changed)
    /// What the presentation is called if nobody says otherwise.
    Q_PROPERTY(QString name READ name NOTIFY slidesChanged)
    /// Rows of {slide, group, words}.
    Q_PROPERTY(amvon::RowList *slides READ slides CONSTANT)
    Q_PROPERTY(int count READ count NOTIFY slidesChanged)
public:
    explicit DraftModel(PagesModel *p);
    Q_INVOKABLE void appear();
    Q_INVOKABLE void load();
    Q_INVOKABLE void create();
    RowList *slides() { return &list; }
    int count() const { return list.count(); }
    /// The given title, or the one in the text, or its first line.
    QString name() const { return name(made); }
    QString name(const LyricDeck &d) const;
    QString title, text, second;
signals:
    void changed();
    void slidesChanged();
private:
    void update();
    PagesModel *const pages;
    RowList list{{"slide", "group", "words"}};
    LyricDeck made;
    QTimer wait;
    int round = 0;
};

/// The page “Files”: a pile of files to import.
class FilesModel : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    /// Rows of {name, path, title, symbol, unusable}.
    Q_PROPERTY(amvon::RowList *files READ files CONSTANT)
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(bool hasText READ hasText NOTIFY changed)
    Q_PROPERTY(bool hasPowerPoint READ hasPowerPoint NOTIFY changed)
    Q_PROPERTY(bool hasPictures READ hasPictures NOTIFY changed)
    /// Files that may already be in the workspace.
    Q_PROPERTY(bool hasReady READ hasReady NOTIFY changed)
    Q_PROPERTY(bool hasOptions READ hasOptions NOTIFY changed)
public:
    explicit FilesModel(PagesModel *p) : pages(p) {}
    Q_INVOKABLE void appear();
    Q_INVOKABLE void choose();
    Q_INVOKABLE void chooseFolder();
    Q_INVOKABLE void drop(const QList<QUrl> &urls);
    Q_INVOKABLE void remove(const QString &path);
    Q_INVOKABLE void clear();
    Q_INVOKABLE void start();
    void add(const QStringList &paths, std::function<void()> then = {});
    RowList *files() { return &list; }
    int count() const { return list.count(); }
    QStringList paths() const;
    bool hasText() const { return kinds.contains(int(fileimport::Kind::Text)); }
    bool hasPowerPoint() const { return kinds.contains(int(fileimport::Kind::PowerPoint)); }
    bool hasPictures() const { return kinds.contains(int(fileimport::Kind::Picture)); }
    bool hasReady() const { return kinds.contains(int(fileimport::Kind::Presentation)) || kinds.contains(int(fileimport::Kind::Bundle)); }
    bool hasOptions() const { return hasText() || hasPowerPoint() || hasPictures() || hasReady(); }
signals:
    void changed();
private:
    void take(const QList<RowList::Row> &rows);
    PagesModel *const pages;
    RowList list{{"name", "path", "title", "symbol", "unusable"}};
    QHash<QString, int> kindOf;
    QSet<int> kinds;
};

/// The page “Export”: which presentations, or which playlist.
class ExportModel : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(bool usesPlaylist READ usesPlaylist WRITE setUsesPlaylist NOTIFY changed)
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY changed)
    /// Rows of {isLibrary, name, on}; the key is the path or the name of the library.
    Q_PROPERTY(amvon::RowList *songs READ songs CONSTANT)
    Q_PROPERTY(bool empty READ isEmpty NOTIFY changed)
    Q_PROPERTY(int chosen READ chosenCount NOTIFY changed)
    /// [{id, name, count}]
    Q_PROPERTY(QVariantList playlists READ playlists NOTIFY changed)
    Q_PROPERTY(QString playlist READ playlist WRITE setPlaylist NOTIFY changed)
    Q_PROPERTY(bool ready READ isReady NOTIFY changed)
    /// [{id, title, symbol, help}]
    Q_PROPERTY(QVariantList formats READ formats CONSTANT)
public:
    explicit ExportModel(PagesModel *p);
    /// The page is about to be seen: takes the open presentation if nothing was chosen.
    Q_INVOKABLE void appear();
    Q_INVOKABLE void toggle(const QString &path);
    /// All presentations of a library, or none if all of them are chosen.
    Q_INVOKABLE void toggleLibrary(const QString &name);
    Q_INVOKABLE void start();
    /// Only the presentation in the show view, or the playlist.
    void begin(bool playlist);
    bool usesPlaylist() const { return withPlaylist; }
    void setUsesPlaylist(bool v) { withPlaylist = v; emit changed(); }
    const QString &search() const { return words; }
    void setSearch(const QString &v) { words = v; show(); }
    RowList *songs() { return &list; }
    bool isEmpty() const { return all.isEmpty(); }
    int chosenCount() const { return int(picked.size()); }
    QVariantList playlists() const;
    QString playlist() const { return amvon::text(list_); }
    void setPlaylist(const QString &v) { list_ = QUuid(v); emit changed(); }
    bool isReady() const;
    QVariantList formats() const;
signals:
    void changed();
private:
    void show();
    struct Library { QString name; QStringList songs; };
    PagesModel *const pages;
    RowList list{{"isLibrary", "name", "on"}};
    QList<Library> all;
    QSet<QString> picked; ///< by `medialink::key`
    QUuid list_;
    QString words;
    bool withPlaylist = false;
};

/// The page “Missing media”.
class MediaModel : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(bool scanned READ isScanned NOTIFY changed)
    /// Rows of {name, path, use, uses, symbol, chosen, label, matches}; matches: [{title, path}].
    Q_PROPERTY(amvon::RowList *missing READ missing CONSTANT)
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(int total READ total NOTIFY changed)
    Q_PROPERTY(int chosen READ chosenCount NOTIFY changed)
    /// Files outside the workspace.
    Q_PROPERTY(int outside READ outsideCount NOTIFY changed)
    Q_PROPERTY(QString summary READ summary NOTIFY changed)
    Q_PROPERTY(QString outsideSize READ outsideSize NOTIFY changed)
    Q_PROPERTY(QString note READ note NOTIFY changed)
public:
    explicit MediaModel(PagesModel *p) : pages(p) {}
    Q_INVOKABLE void appear();
    Q_INVOKABLE void scanNow();
    Q_INVOKABLE void search();
    Q_INVOKABLE void pick(const QString &id);
    /// An empty path leaves the file as it is.
    Q_INVOKABLE void choose(const QString &id, const QString &path);
    Q_INVOKABLE void relink();
    Q_INVOKABLE void gather();
    void searchIn(const QStringList &folders);
    bool isScanned() const { return scan.has_value(); }
    RowList *missing() { return &list; }
    int count() const { return list.count(); }
    int total() const { return scan ? int(scan->items.size()) : 0; }
    int chosenCount() const { return int(map.size()); }
    int outsideCount() const { return away; }
    QString summary() const;
    QString outsideSize() const { return byteSize(awayBytes); }
    QString note() const;
signals:
    void changed();
private:
    void show();
    void drop();
    PagesModel *const pages;
    RowList list{{"name", "path", "use", "uses", "symbol", "chosen", "label", "matches"}};
    std::optional<MediaScan> scan;
    QHash<QString, QList<MediaSearch::Match>> matches;
    relinker::Map map;
    int searched = 0, away = 0;
    qint64 awayBytes = 0;
};

/// The page “Backups”.
class BackupModel : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    /// Rows of {date, kind, size, foreign}; the key is the path.
    Q_PROPERTY(amvon::RowList *files READ files CONSTANT)
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(QString selected READ selected WRITE select NOTIFY changed)
    /// What could be put back: [{id, title, symbol, detail, names}].
    Q_PROPERTY(QVariantList parts READ parts NOTIFY changed)
    Q_PROPERTY(QStringList chosen READ chosenParts NOTIFY changed)
    Q_PROPERTY(QString same READ same NOTIFY changed)
    Q_PROPERTY(bool compared READ isCompared NOTIFY changed)
    Q_PROPERTY(QString problem READ problemText NOTIFY changed)
public:
    explicit BackupModel(PagesModel *p);
    Q_INVOKABLE void appear();
    Q_INVOKABLE void makeNow();
    Q_INVOKABLE void openFile();
    Q_INVOKABLE void openFolder();
    Q_INVOKABLE void toggle(const QString &id);
    Q_INVOKABLE void restore();
    Q_INVOKABLE void remove(const QString &path);
    Q_INVOKABLE void reveal(const QString &path);
    RowList *files() { return &list; }
    int count() const { return list.count(); }
    const QString &selected() const { return path; }
    void select(const QString &path);
    QVariantList parts() const;
    QStringList chosenParts() const { return QStringList(chosen.cbegin(), chosen.cend()); }
    QString same() const;
    bool isCompared() const { return result.has_value(); }
    const QString &problemText() const { return problem; }
signals:
    void changed();
private:
    void show();
    void compare();
    void take(const BackupFile &b, bool folder);
    std::optional<BackupFile> file(const QString &path) const;
    PagesModel *const pages;
    RowList list{{"date", "kind", "size", "foreign"}};
    std::optional<BackupFile> other;
    bool isFolder = false;
    std::unique_ptr<QTemporaryDir> packed;
    QString path, problem;
    std::optional<QList<backups::Part>> result;
    QSet<QString> chosen;
    int round = 0;
};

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
