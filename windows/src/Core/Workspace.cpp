#include "Workspace.h"
#include <QCollator>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QCoreApplication>
#include <QPointer>
#include <QThread>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace amvon {

namespace files {
bool write(const QString &path, const QByteArray &data, QString *error)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    // On Windows a virus scanner or the search index may hold the old file for a moment.
    for (int attempt = 0;; ++attempt) {
        QSaveFile f(path);
        if (f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.commit()) return true;
        if (attempt == 4) { if (error) *error = f.errorString(); return false; }
        QThread::msleep(40);
    }
}
std::optional<QByteArray> read(const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? std::optional(f.readAll()) : std::nullopt; }
QString safeName(const QString &name)
{
    QString s = name;
    for (QChar &c : s) if (c.unicode() < 32 || QStringLiteral("<>:\"/\\|?*").contains(c)) c = u'-';
    while (s.endsWith(u'.') || s.endsWith(u' ')) s.chop(1);
    s = s.trimmed();
    static const QRegularExpression reserved(QStringLiteral("^(con|prn|aux|nul|com[0-9]|lpt[0-9])(\\..*)?$"), QRegularExpression::CaseInsensitiveOption);
    if (reserved.match(s).hasMatch()) s.prepend(u'_');
    return s.isEmpty() ? QStringLiteral("Untitled") : s.left(180);
}
QString standard(const QString &path) { return path.isEmpty() ? path : QDir::cleanPath(QFileInfo(QDir::fromNativeSeparators(path)).absoluteFilePath()); }
bool same(const QString &a, const QString &b) { return !standard(a).compare(standard(b), Qt::CaseInsensitive); }
QString freePath(const QString &folder, const QString &name, const QString &ending)
{
    const QString base = folder + u'/' + safeName(name);
    QString p = base + ending;
    for (int n = 2; QFileInfo::exists(p); ++n) p = base + u' ' + QString::number(n) + ending;
    return p;
}
bool before(const QString &a, const QString &b)
{
    static const QCollator c = [] { QCollator c; c.setNumericMode(true); c.setCaseSensitivity(Qt::CaseInsensitive); return c; }();
    return c.compare(a, b) < 0;
}
} // namespace files

StoreBase::StoreBase(const QString &path, QObject *parent) : QObject(parent), file(path)
{
    pending.setSingleShot(true);
    pending.setInterval(400);
    connect(&pending, &QTimer::timeout, this, &StoreBase::save);
}
StoreBase::StoreBase(Workspace &home, const QString &name, QObject *parent) : StoreBase(home.settingsPath(name), parent) { home.keep(this); }
QString StoreBase::name() const { return QFileInfo(file).completeBaseName(); }
QString StoreBase::title() const
{
    QString t = name();
    t.replace(u'-', u' ');
    if (!t.isEmpty()) t[0] = t[0].toUpper();
    return t;
}
void StoreBase::tell(const QString &text, const QString &where) { qWarning("Amvon: %s", qPrintable(text)); emit trouble(text, where); }
QString StoreBase::setAside(const QByteArray &data)
{
    const QString to = file + QStringLiteral(".unreadable-%1").arg(QDateTime::currentSecsSinceEpoch());
    if (files::write(to, data)) return to;
    locked = true;
    return {};
}
void StoreBase::load()
{
    if (!QFileInfo::exists(file)) return;
    // On Windows a virus scanner or the search index may hold the file for a moment.
    std::optional<QByteArray> data;
    for (int attempt = 0; attempt < 5 && !(data = files::read(file)); ++attempt) QThread::msleep(40);
    if (!data) {
        locked = true;
        tell(QStringLiteral("“%1” cannot be read right now. Changes to it are not saved, so that nothing is lost.").arg(title()), file);
        return;
    }
    const auto doc = QJsonDocument::fromJson(*data);
    if (!doc.isArray()) { tell(QStringLiteral("“%1” could not be read and starts afresh. The file as it was is kept next to it.").arg(title()), setAside(*data)); return; }
    int lost = 0;
    decode(doc.array(), lost);
    if (lost > 0) tell(QStringLiteral("%1 of “%2” could not be read. The file as it was is kept next to it.").arg(lost == 1 ? QStringLiteral("One entry") : QStringLiteral("%1 entries").arg(lost), title()), setAside(*data));
}
void StoreBase::save()
{
    pending.stop();
    if (locked) return;
    QString error;
    if (files::write(file, QJsonDocument(encode()).toJson(), &error)) { failing = false; return; }
    if (!failing) { failing = true; tell(QStringLiteral("“%1” could not be saved: %2").arg(title(), error), {}); }
}
bool StoreBase::replace(const QByteArray &data)
{
    const auto doc = QJsonDocument::fromJson(data);
    if (!doc.isArray()) return false;
    int lost = 0;
    decode(doc.array(), lost);
    locked = false;
    save();
    emit changed();
    emit replaced();
    return true;
}

QString Workspace::defaultRoot()
{
#ifdef Q_OS_WIN
    // Local, not roaming: songs and copied media would make signing in slow where profiles are kept on a server.
    return files::standard(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Amvon/Workspaces/Main"));
#else
    // Only for development: never the folder of the Mac app.
    return files::standard(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Amvon for Windows/Workspaces/Main"));
#endif
}
static QList<ScreenSpec> defaultScreens() { ScreenSpec a, b; a.name = QStringLiteral("Main"); b.name = QStringLiteral("Stage"); b.isStage = true; return {a, b}; }
static QList<ClearGroupSpec> defaultClearGroups() { ClearGroupSpec g; g.name = QStringLiteral("All"); g.layers = LayerSet::all().without(OutputLayer::Mask); return {g}; }
static QList<LookSpec> defaultLooks() { LookSpec l; l.name = QStringLiteral("Default"); return {l}; }

Workspace::Workspace(const QString &r, QObject *parent)
    : QObject(parent), root(files::standard(r)),
      playlists(*this, QStringLiteral("playlists")), media(*this, QStringLiteral("media")), timers(*this, QStringLiteral("timers")), props(*this, QStringLiteral("props")), macros(*this, QStringLiteral("macros")),
      clearGroups(*this, QStringLiteral("clear-groups"), defaultClearGroups()), screens(*this, QStringLiteral("screens"), defaultScreens()), looks(*this, QStringLiteral("looks"), defaultLooks()),
      masks(*this, QStringLiteral("masks")), stageLayouts(*this, QStringLiteral("stage-layouts")), groupColors(*this, QStringLiteral("groups"), defaultGroups()), slideLabels(*this, QStringLiteral("labels")),
      externalLibraries(*this, QStringLiteral("external-libraries")), mediaRules(*this, QStringLiteral("media-rules"))
{
    for (const QString &p : {librariesPath() + QStringLiteral("/Default"), themesPath(), mediaPath(), backupsPath()}) QDir().mkpath(p);
    // Defaults get fresh identifiers; keep them once so references stay valid.
    screens.save(); looks.save(); clearGroups.save();
    reloadLibraries();
}
/// What is known of a linked folder. Asking for one on a network drive that is gone takes up to a minute, so a thread of its own asks.
struct Workspace::Folder {
    std::mutex lock;
    std::condition_variable answered;
    bool asking = false, isThere = false;
    bool isSlow = false, isAwaited = false; // the last answer took long; the list was made without waiting for this one
};
static constexpr std::chrono::milliseconds patience{400};
bool Workspace::isThere(const QString &path)
{
    auto &f = folders[path];
    if (!f) f = std::make_shared<Folder>();
    std::unique_lock l(f->lock);
    if (!f->asking) {
        f->asking = true;
        std::thread([f, path, self = QPointer(this)] {
            const auto began = std::chrono::steady_clock::now();
            const bool there = QFileInfo(path).isDir();
            const std::scoped_lock l(f->lock);
            const bool news = f->isAwaited && there != f->isThere;
            f->isSlow = std::chrono::steady_clock::now() - began > patience;
            f->asking = f->isAwaited = false; f->isThere = there;
            f->answered.notify_all();
            // Nobody waited for it any more: the list is made again from what is known now.
            if (news && qApp) QMetaObject::invokeMethod(qApp, [self] { if (self) self->list([w = self.data()](const QString &p) { const auto k = w->folders.value(p); if (!k) return false; const std::scoped_lock l(k->lock); return k->isThere; }); }, Qt::QueuedConnection);
        }).detach();
    }
    if (!f->isSlow) f->answered.wait_for(l, patience, [&] { return !f->asking; });
    f->isSlow = f->isAwaited = f->asking;
    return f->isThere;
}
void Workspace::reloadLibraries() { list([this](const QString &p) { return isThere(p); }); }
void Workspace::list(const std::function<bool(const QString &)> &isThere)
{
    QList<Library> l;
    for (const auto &i : QDir(librariesPath()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) l.append({i.fileName(), i.absoluteFilePath(), false});
    for (const QString &p : externalLibraries.items()) if (isThere(p)) l.append({QFileInfo(p).fileName(), files::standard(p), true});
    std::sort(l.begin(), l.end(), [](const Library &a, const Library &b) { return files::before(a.name, b.name); });
    if (l != found) { found = l; emit librariesChanged(); }
    emit librariesRead();
}
QStringList Workspace::presentations(const Library &l) const
{
    QStringList r;
    for (const auto &i : QDir(l.path).entryInfoList({QStringLiteral("*.pro")}, QDir::Files)) if (!i.fileName().startsWith(u'.')) r.append(i.absoluteFilePath());
    std::sort(r.begin(), r.end(), [](const QString &a, const QString &b) { return files::before(QFileInfo(a).completeBaseName(), QFileInfo(b).completeBaseName()); });
    return r;
}
std::optional<ProTheme> Workspace::theme(const QString &name) const { const auto d = files::read(themesPath() + u'/' + name + QStringLiteral("/Theme")); return d ? ProTheme::parse(*d) : std::nullopt; }
QStringList Workspace::themeNames() const
{
    QStringList r;
    const QDir base(themesPath());
    for (QDirIterator i(themesPath(), {QStringLiteral("Theme")}, QDir::Files, QDirIterator::Subdirectories); i.hasNext();) r.append(base.relativeFilePath(QFileInfo(i.next()).absolutePath()));
    r.sort();
    return r;
}
std::optional<ProSlide> Workspace::themeSlide(const std::optional<ThemeReference> &r) const
{
    if (!r) return std::nullopt;
    if (const auto t = theme(r->theme)) for (const auto &s : t->slides) if (sameID(s.id(), r->slideID)) return s.slide();
    return std::nullopt;
}
QString Workspace::locate(const QString &p, const QList<Library> &among)
{
    if (p.isEmpty() || QFileInfo::exists(p)) return files::standard(p);
    const QStringList parts = QDir::fromNativeSeparators(p).split(u'/', Qt::SkipEmptyParts);
    if (parts.size() < 2) return p;
    for (const auto &l : among)
        if (!l.name.compare(parts[parts.size() - 2], Qt::CaseInsensitive)) { const QString q = l.path + u'/' + parts.last(); if (QFileInfo::exists(q)) return q; }
    return p;
}
bool Workspace::isPassing(const QString &file)
{
    const QString p = files::standard(file);
    return p.contains(QStringLiteral("/TemporaryItems/")) || p.startsWith(files::standard(QDir::tempPath()) + u'/', Qt::CaseInsensitive);
}
std::optional<QString> Workspace::home(const QString &file, bool passing, QString *error) const { return copiesMedia() || passing || isPassing(file) ? copy(file, mediaPath(), error) : std::optional(files::standard(file)); }
static bool sameContents(const QString &a, const QString &b)
{
    QFile x(a), y(b);
    if (!x.open(QIODevice::ReadOnly) || !y.open(QIODevice::ReadOnly) || x.size() != y.size()) return false;
    while (!x.atEnd()) if (x.read(1 << 20) != y.read(1 << 20)) return false;
    return true;
}
std::optional<QString> Workspace::copy(const QString &file, const QString &folder, QString *error)
{
    const QString from = files::standard(file);
    if (from.startsWith(files::standard(folder) + u'/', Qt::CaseInsensitive)) return from;
    QDir().mkpath(folder);
    const QFileInfo i(from);
    const QString ending = i.suffix().isEmpty() ? QString() : u'.' + i.suffix();
    QString to = folder + u'/' + i.fileName();
    for (int n = 2; QFileInfo::exists(to); ++n) {
        if (sameContents(from, to)) return to;
        to = folder + u'/' + i.completeBaseName() + u' ' + QString::number(n) + ending;
    }
    QFile f(from);
    if (f.copy(to)) return to;
    if (error) *error = f.errorString();
    return std::nullopt;
}
void Workspace::keep(StoreBase *list)
{
    all.append(list);
    connect(list, &QObject::destroyed, this, [this, list] { all.removeOne(list); });
    connect(list, &StoreBase::trouble, this, [this](const QString &text, const QString &file) { if (told) told(text, file); else untold.append({text, file}); });
}
void Workspace::onTrouble(std::function<void(const QString &, const QString &)> f)
{
    told = std::move(f);
    if (told) for (const auto &[text, file] : std::exchange(untold, {})) told(text, file);
}
void Workspace::flush() { for (auto *s : std::as_const(all)) s->flush(); }
QList<NamedColor> Workspace::defaultGroups()
{
    return {{"Verse 1", {0.13, 0.55, 0.60}, "A"}, {"Verse 2", {0.11, 0.47, 0.52}, "S"}, {"Verse 3", {0.09, 0.39, 0.44}, "D"}, {"Chorus", {0.82, 0.42, 0.20}, "C"}, {"Chorus 2", {0.70, 0.34, 0.16}, "X"}, {"Bridge", {0.47, 0.36, 0.72}, "B"},
            {"Pre-chorus", {0.72, 0.36, 0.55}, "P"}, {"Intro", {0.62, 0.58, 0.24}, "I"}, {"Ending", {0.42, 0.45, 0.50}, "E"}, {"Blank", {0.2, 0.2, 0.22}, {}}};
}

} // namespace amvon
