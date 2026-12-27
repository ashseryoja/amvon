#include "Catalog.h"
#include "Auth.h"
#include "Automation/Commands/RemoteActions.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>

namespace amvon {

namespace {
/// The real place of a file or folder, links followed.
QString real(const QString &path) { const QString r = QFileInfo(path).canonicalFilePath(); return r.isEmpty() ? files::standard(path) : r; }
bool below(const QString &file, const QString &folder) { return file.startsWith(folder.endsWith(u'/') ? folder : folder + u'/', Qt::CaseInsensitive); }
}

QString Catalog::id(const QString &path) { return QString::fromLatin1(base64Url(QCryptographicHash::hash(files::standard(path).toUtf8(), QCryptographicHash::Sha256).left(12))); }

QStringList Catalog::presentations(const Library &library)
{
    const QString root = real(library.path);
    QStringList list;
    for (const auto &p : context->workspace()->presentations(library)) if (below(real(p), root)) { list.append(p); known.insert(id(p), p); }
    return list;
}
const Library *Catalog::library(const QString &wanted) const
{
    for (const auto &l : context->workspace()->libraries()) if (id(l.path) == wanted) return &l;
    return nullptr;
}
bool Catalog::isInside(const QString &path) const
{
    const QFileInfo f(files::standard(path));
    if (f.suffix().compare(QStringLiteral("pro"), Qt::CaseInsensitive) != 0 || !f.isFile()) return false;
    for (const auto &l : context->workspace()->libraries()) if (files::same(l.path, f.absolutePath()) && below(real(f.filePath()), real(l.path))) return true;
    return false;
}
std::optional<QString> Catalog::path(const QString &wanted)
{
    if (const auto i = known.constFind(wanted); i != known.constEnd() && isInside(*i)) return *i;
    known.remove(wanted);
    for (const auto &l : context->workspace()->libraries()) for (const auto &p : presentations(l)) if (id(p) == wanted) return p;
    return std::nullopt;
}
PresentationDocument *Catalog::document(const QString &wanted)
{
    const auto p = path(wanted);
    if (!p) throw ActionError{404, QStringLiteral("There is no such presentation")};
    auto *d = context->documents()->document(*p);
    if (!d) throw ActionError{409, QStringLiteral("This presentation cannot be opened")};
    return d;
}
std::optional<QString> Catalog::idOf(const QString &path)
{
    if (path.isEmpty()) return std::nullopt;
    const QString p = files::standard(QDir::isAbsolutePath(path) ? context->workspace()->locate(path) : context->workspace()->librariesPath() + u'/' + path);
    if (!isInside(p)) return std::nullopt;
    const QString i = id(p);
    known.insert(i, p);
    return i;
}

} // namespace amvon
