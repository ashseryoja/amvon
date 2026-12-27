#include "NDILibrary.h"
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QMutex>
#include <QStandardPaths>

namespace amvon {

static QStringList places()
{
    QStringList l;
#ifdef Q_OS_WIN
    const QString name = QStringLiteral("Processing.NDI.Lib.x64.dll");
#else
    const QString name = QStringLiteral("libndi.dylib");
#endif
    for (const char *v : {"NDI_RUNTIME_DIR_V6", "NDI_RUNTIME_DIR_V5"}) if (const QString d = qEnvironmentVariable(v); !d.isEmpty()) l.append(QDir(d).filePath(name));
#ifdef Q_OS_WIN
    // The names above reach only programs started after NDI was installed. Its folders are found without them, the newest first.
    for (const char *v : {"ProgramW6432", "ProgramFiles"}) {
        const QString d = qEnvironmentVariable(v);
        if (d.isEmpty()) continue;
        const QDir home(QDir(d).filePath(QStringLiteral("NDI")));
        const auto of = [](const QDir &x) { return x.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed); };
        for (const auto &a : of(home)) {
            const QDir one(home.filePath(a));
            l.append(one.filePath(name));
            for (const auto &b : of(one)) {
                const QDir two(one.filePath(b));
                l.append(two.filePath(name));
                if (b.contains(QStringLiteral("untime"))) for (const auto &c : of(two)) l.append(QDir(two.filePath(c)).filePath(name));
            }
        }
    }
#else
    for (const char *d : {"/usr/local/lib", "/opt/homebrew/lib", "/Library/NDI SDK for Apple/lib/macOS"}) l.append(QString::fromLatin1(d) + u'/' + name);
    for (const auto &p : {QStringLiteral("/Applications"), QDir::home().filePath(QStringLiteral("Applications"))})
        for (const char *t : {"NDI Scan Converter", "NDI Video Monitor", "NDI Test Patterns"}) l.append(p + u'/' + QString::fromLatin1(t) + QStringLiteral(".app/Contents/Frameworks/") + name);
#endif
    return l;
}
QString NDILibrary::find()
{
    static QMutex lock;
    static QString known;
    static QElapsedTimer asked;
    QMutexLocker l(&lock);
    if (!known.isEmpty() && QFileInfo::exists(known)) return known;
    // Asked often while the setup window is open.
    if (asked.isValid() && asked.elapsed() < 1000) return {};
    known.clear();
    for (const auto &p : places()) if (QFileInfo::exists(p)) { known = p; return known; }
    asked.start();
    return {};
}
NDILibrary::NDILibrary(const QString &path) : library(path)
{
    library.setLoadHints(QLibrary::PreventUnloadHint);
    if (!library.load()) { qWarning("Amvon: the NDI library could not be opened: %s", qPrintable(library.errorString())); return; }
    const auto start = function<ndi::Initialize>("initialize");
    create = function<ndi::SendCreate>("send_create"); destroy = function<ndi::SendDestroy>("send_destroy");
    video = function<ndi::SendVideo>("send_send_video_async_v2"); audio = function<ndi::SendAudio>("send_send_audio_v3");
    connections = function<ndi::SendConnections>("send_get_no_connections"); source = function<ndi::SendSource>("send_get_source_name");
    tally = function<ndi::SendTally>("send_get_tally");
    if (!start || !create || !destroy || !video || !audio || !connections || !source || !start()) return;
    if (const auto v = function<ndi::Version>("version")) version = QString::fromUtf8(v());
    isReady = true;
}
const NDILibrary *NDILibrary::shared()
{
    static QMutex lock;
    static const NDILibrary *opened = nullptr;
    QMutexLocker l(&lock);
    if (opened) return opened;
    const QString p = find();
    if (p.isEmpty()) return nullptr;
    auto *n = new NDILibrary(p);
    if (n->isReady) opened = n; else delete n;
    return opened;
}

} // namespace amvon
