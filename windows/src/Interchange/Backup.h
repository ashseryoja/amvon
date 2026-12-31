#pragma once
#include "Core/Feature.h"
#include "Core/Store.h"
#include "Interchange/Report.h"
#include "Interchange/Settings.h"
#include "Interchange/Work.h"
#include <QDateTime>
#include <QFile>
#include <QMutex>
#include <QTimer>

namespace amvon {

class BibleShelf;

struct BackupManifest {
    enum class Kind { Automatic, Manual, BeforeRestore };
    static QString formatName() { return QStringLiteral("amvon-backup"); }
    static constexpr int current = 1;
    QString format = formatName();
    int version = current;
    /// A moment in UTC, as “2026-12-28T09:30:00Z”.
    QString created;
    Kind kind = Kind::Manual;
    QString root, fingerprint;
    bool hasMedia = false;
    int presentations = 0, themes = 0;
    template<class V, class S> static void fields(V &v, S &s)
    {
        v("format", s.format); v("version", s.version); v("created", s.created); v("kind", s.kind); v("root", s.root); v("fingerprint", s.fingerprint); v("hasMedia", s.hasMedia); v("presentations", s.presentations); v("themes", s.themes);
    }
    bool operator==(const BackupManifest &) const = default;
};
QString title(BackupManifest::Kind k);
/// One backup on disk.
struct BackupFile {
    QString path;
    qint64 bytes = 0;
    BackupManifest manifest;
    QDateTime created() const { return QDateTime::fromString(manifest.created, Qt::ISODate); }
    bool operator==(const BackupFile &) const = default;
};

/// A whole workspace in one ZIP file, the same on a Mac and here.
namespace backups {
inline const QString extension = QStringLiteral("amvonbackup");
struct Source { QString path, file; qint64 bytes = 0; QDateTime changed; };
QList<Source> sources(const QString &root, bool media);
/// Changes whenever a file is added, removed or edited. Settings are written again and again without a change, so their content counts instead of the date.
QString fingerprint(const QList<Source> &s);
inline QString folder(const QString &root) { return root + QStringLiteral("/Backups/Workspace"); }
/// `writtenIn` is the folder the paths in the settings begin with, if it is another one.
BackupFile make(const QString &root, const QString &folder, BackupManifest::Kind kind, bool media, const StopSign &sign = {}, const ProgressReport &progress = {}, const QString &writtenIn = {});
BackupFile open(const QString &path);
/// Newest first. Files that are not our backups are left out.
QList<BackupFile> list(const QString &folder);
/// Removes the oldest automatic backups of this workspace. Those made by hand stay until they are deleted by hand.
void prune(const QString &folder, const QString &root, int keep);

struct Part {
    QString id, title, symbol;
    /// In the backup but not here now · different here · the same · only here now (these always stay).
    QStringList missing, changed;
    int same = 0, onlyHere = 0;
    bool differs() const { return !missing.isEmpty() || !changed.isEmpty(); }
};
/// Settings files name the same thing with different words, so the content is compared, not the bytes.
QList<Part> compare(const BackupFile &b, const QString &root);
/// How a settings file is called for people, and its symbol.
std::pair<QString, QString> settingsTitle(const QString &id);
/// Paths of the workspace the settings came from become paths of this one. Files kept elsewhere below somebody's home are looked for below this user's home.
QByteArray localised(const QByteArray &json, const QString &from, const QString &to);
/// Sets and dictionaries are written in a new order every time, so lists of plain values and lists of key, value, key, value are sorted before comparing.
QByteArray canonical(const QByteArray &json);
/// The folder another workspace had while its settings were written, guessed from the paths in its playlists. For a workspace copied from another computer.
QString formerRoot(const QString &folder);
bool looksLikeWorkspace(const QString &folder);
/// Packs a workspace copied from another computer, so it can be compared and put back like any other backup. The folder is only read.
BackupFile fromWorkspace(const QString &folder, const QString &temporary, const StopSign &sign = {}, const ProgressReport &progress = {});
}

/// Makes backups on time and puts them back.
class BackupKeeper : public QObject {
    Q_OBJECT
public:
    BackupKeeper(AppContext *context, Store<InterchangeSettings> *settings, QObject *parent = nullptr);
    ~BackupKeeper() override;
    QList<BackupFile> files() const { return known; }
    QString folder() const;
    QString lastError() const { return problem; }
    /// The first look comes a minute after the start, so opening the program stays quick.
    void start();

    // These work in any thread and wait for the main one where they need it.
    void refresh();
    /// A backup is due when the time has come and something has changed since the last one.
    std::optional<BackupFile> runIfDue(const QDateTime &now = QDateTime::currentDateTimeUtc(), const StopSign &sign = {});
    BackupFile make(BackupManifest::Kind kind, const StopSign &sign = {}, const ProgressReport &progress = {});
    /// Puts chosen parts back. What was made since the backup stays, and the present state is backed up first.
    Report restore(const BackupFile &b, const QSet<QString> &parts, const StopSign &sign = {}, const ProgressReport &progress = {});
    /// The file goes to the Recycle Bin.
    void remove(const QString &path);
    /// Puts a file into the Recycle Bin. Tests replace it, so that nothing of theirs ends up there.
    std::function<void(const QString &)> discard = [](const QString &path) { QFile::moveToTrash(path); };
signals:
    void changed();
private:
    void tick();
    /// The list in memory is replaced too. False: nothing in this program holds it.
    bool adopt(const QString &id, const QByteArray &json);
    AppContext *context;
    Store<InterchangeSettings> *settings;
    QList<BackupFile> known;
    QString problem;
    QMutex working;
    QTimer timer;
    StopSign sign;
};

} // namespace amvon

AMVON_NAMES(amvon::BackupManifest::Kind, {BackupManifest::Kind::Automatic, "automatic"}, {BackupManifest::Kind::Manual, "manual"}, {BackupManifest::Kind::BeforeRestore, "beforeRestore"})
