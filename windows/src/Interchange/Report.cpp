#include "Report.h"
#include "Core/Workspace.h"
#include "Work.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QThread>
#include <QUuid>

using namespace Qt::StringLiterals;

namespace amvon {

QString Report::text() const
{
    QStringList out{title};
    for (const auto &l : lines) {
        const QString mark = l.level == Level::Done ? u"Done"_s : l.level == Level::Note ? u"Note"_s : l.level == Level::Skipped ? u"Skipped"_s : u"Failed"_s;
        out.append(mark + u": "_s + l.text + (l.detail.isEmpty() ? QString() : u". "_s + l.detail));
    }
    return out.join(u'\n');
}
QString title(ConflictPolicy p) { return p == ConflictPolicy::Skip ? u"Keep mine"_s : p == ConflictPolicy::Replace ? u"Replace mine"_s : u"Keep both"_s; }
QString help(ConflictPolicy p)
{
    return p == ConflictPolicy::Skip ? u"Whatever is already in Amvon stays as it is; only new things are added."_s
         : p == ConflictPolicy::Replace ? u"Things in Amvon are replaced. Presentations are copied to Backups first."_s
                                        : u"Changed things arrive as a second copy with a number in the name."_s;
}
QString counted(qint64 n) { return QLocale().toString(n); }
QString plural(qint64 n, const char *one, const char *many) { return counted(n) + u' ' + (n == 1 ? QString::fromLatin1(one) : many ? QString::fromLatin1(many) : QString::fromLatin1(one) + u's'); }
QString tally(const QList<std::pair<int, QString>> &parts)
{
    QStringList l;
    for (const auto &[n, what] : parts) if (n > 0) l.append(counted(n) + u' ' + what);
    return l.isEmpty() ? u"nothing to copy"_s : l.join(u", "_s);
}
QString byteSize(qint64 n) { return QLocale(QLocale::English).formattedDataSize(n, n < 1000 * 1000 ? 0 : 1, QLocale::DataSizeSIFormat).replace(u"kB"_s, u"KB"_s); }

namespace {
/// Under a name of its own first, so a copy that breaks off never looks like a file.
void place(const QString &source, const QString &target)
{
    const QString part = QFileInfo(target).absolutePath() + u"/.amvon-"_s + text(QUuid::createUuid()) + u".part"_s;
    struct Clean { QString p; ~Clean() { if (!p.isEmpty()) QFile::remove(p); } } clean{part};
    QFile from(source);
    if (!from.copy(part)) throw Failure(from.error() == QFile::OpenError || from.error() == QFile::ReadError ? Failure::Kind::Unreadable : Failure::Kind::Disk, from.error() == QFile::OpenError || from.error() == QFile::ReadError ? QFileInfo(source).fileName() : from.errorString());
    QFile::setPermissions(part, QFile::permissions(part) | QFile::WriteOwner);
    if (!safecopy::sameContent(source, part)) throw Failure(Failure::Kind::Disk, u"The copy is not the same as the original."_s);
    if (QFileInfo::exists(target)) {
        // The old file stays until the new one is in its place.
        const QString old = part + u".old"_s;
        if (!safecopy::move(target, old)) throw Failure(Failure::Kind::Disk, u"“"_s + QFileInfo(target).fileName() + u"” is in use."_s);
        if (!safecopy::move(part, target)) { safecopy::move(old, target); throw Failure(Failure::Kind::Disk, u"“"_s + QFileInfo(target).fileName() + u"” could not be replaced."_s); }
        QFile::remove(old);
    } else if (!safecopy::move(part, target)) throw Failure(Failure::Kind::Disk, u"“"_s + QFileInfo(target).fileName() + u"” could not be written."_s);
    clean.p.clear();
}
}

bool safecopy::move(const QString &from, const QString &to)
{
    for (int n = 0; n < 20 && QFileInfo::exists(from) && !QFileInfo::exists(to); ++n) {
        if (QFile::rename(from, to)) return true;
        QThread::msleep(50);
    }
    return false;
}
bool safecopy::sameContent(const QString &a, const QString &b)
{
    QFile x(a), y(b);
    if (!x.open(QIODevice::ReadOnly) || !y.open(QIODevice::ReadOnly) || x.size() != y.size()) return false;
    QByteArray p(1 << 18, Qt::Uninitialized), q(1 << 18, Qt::Uninitialized);
    while (true) {
        const qint64 n = x.read(p.data(), p.size()), m = y.read(q.data(), q.size());
        if (n != m || n < 0) return false;
        if (n == 0) return true;
        if (memcmp(p.constData(), q.constData(), size_t(n)) != 0) return false;
    }
}
QString safecopy::stamp(const QDateTime &d) { return QLocale::c().toString(d, u"yyyy-MM-dd HH-mm-ss"_s); }
void safecopy::keep(const QString &path, const QString &backups)
{
    QDir().mkpath(backups);
    const QFileInfo i(path);
    QFile f(path);
    if (!f.copy(files::freePath(backups, i.completeBaseName() + u' ' + stamp(), i.suffix().isEmpty() ? QString() : u'.' + i.suffix()))) throw Failure(Failure::Kind::Disk, f.errorString());
}
safecopy::Result safecopy::copy(const QString &source, const QString &folder, const QString &name, ConflictPolicy policy, const QString &backups)
{
    if (!QDir().mkpath(folder)) throw Failure(Failure::Kind::Disk, u"The folder “"_s + QFileInfo(folder).fileName() + u"” could not be made."_s);
    const QString target = folder + u'/' + (name.isEmpty() ? QFileInfo(source).fileName() : name);
    if (!QFileInfo::exists(target)) { place(source, target); return {Outcome::Copied, target}; }
    if (sameContent(source, target)) return {Outcome::Identical, target};
    if (policy == ConflictPolicy::Skip) return {Outcome::Kept, target};
    if (policy == ConflictPolicy::Replace) { keep(target, backups); place(source, target); return {Outcome::Replaced, target}; }
    // A second run must not add a third copy.
    const QFileInfo i(target);
    for (int n = 2;; ++n) {
        const QString u = folder + u'/' + i.completeBaseName() + u' ' + QString::number(n) + (i.suffix().isEmpty() ? QString() : u'.' + i.suffix());
        if (!QFileInfo::exists(u)) { place(source, u); return {Outcome::Copied, u}; }
        if (sameContent(source, u)) return {Outcome::Identical, u};
    }
}

} // namespace amvon
