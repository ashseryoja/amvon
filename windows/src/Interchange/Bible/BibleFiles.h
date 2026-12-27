#pragma once
#include "Bible.h"
#include "Interchange/Work.h"
#include <QStringList>

namespace amvon {

/// Reads Bible files of several formats, told apart by their content.
namespace biblefile {
/// Endings of names, without the point.
const QStringList &extensions();
constexpr qint64 limit = qint64(200) << 20;
/// A file, an archive or a folder with one file per book.
Bible read(const QString &path, const StopSign &sign = {});
enum class Kind { Usfm, Osis, Zefania, Simple, SoftProjector };
std::optional<Kind> kind(const QByteArray &d);
/// Joins parts of the same book, fills in names and guesses the language from the letters.
Bible finished(const Bible &b);
}

/// Collects verses as they come, whatever their order.
class BibleCollector {
public:
    QList<Bible::Book> books;
    void name(const QString &code, const QString &name);
    void add(const QString &code, int chapter, int verse, std::optional<int> end, const QString &text);
    /// One space between words, no hyphens for the end of a line, no marks of a paragraph.
    static QString clean(const QString &s);
private:
    qsizetype place(const QString &code);
    QHash<QString, qsizetype> index;
};

/// Bible modules made for ProPresenter: `bible.db3` (SQLite) with `rvmetadata.xml` next to it. The file is not trusted.
namespace biblemodule {
constexpr const char *fileExtension = "db3", *metadataName = "rvmetadata.xml";
/// The module a folder holds. Nothing if there is none.
QString inside(const QString &folder);
Bible read(const QString &db);
Bible read(const QByteArray &d, const QByteArray &metadata, const QString &name);
}

} // namespace amvon
