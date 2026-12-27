#include "BibleBooks.h"
#include "BibleFiles.h"
#include "Interchange/Sqlite.h"
#include "Interchange/Xml.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>

using namespace Qt::StringLiterals;

namespace amvon {

using K = Failure::Kind;

QString biblemodule::inside(const QString &folder)
{
    QStringList all;
    for (const auto &f : QDir(folder).entryInfoList(QDir::Files)) {
        if (f.suffix().compare(QLatin1String(fileExtension), Qt::CaseInsensitive)) continue;
        if (!f.fileName().compare(u"bible.db3"_s, Qt::CaseInsensitive)) return f.filePath();
        all.append(f.filePath());
    }
    if (all.size() > 1) throw Failure(K::ModuleSeveral, QFileInfo(folder).fileName());
    return all.value(0);
}
Bible biblemodule::read(const QString &db)
{
    const QFileInfo i(db);
    const QString title = i.completeBaseName(), folder = i.absolutePath();
    if (i.size() > biblefile::limit) throw Failure(K::BibleTooLarge, i.fileName());
    QFile f(db), meta(folder + u'/' + QLatin1String(metadataName));
    if (!f.open(QIODevice::ReadOnly)) throw Failure(K::Missing, i.fileName());
    const QByteArray about = meta.size() <= 1 << 20 && meta.open(QIODevice::ReadOnly) ? meta.readAll() : QByteArray();
    return read(f.readAll(), about, title.toLower() == u"bible" ? QFileInfo(folder).fileName() : title);
}
Bible biblemodule::read(const QByteArray &d, const QByteArray &metadata, const QString &name)
{
    constexpr qsizetype rowLimit = 200000, textLimit = 64 << 10;
    if (!SqliteFile::isOne(d)) throw Failure(K::ModuleLocked, name);
    Bible b;
    b.name = name;
    try {
        const SqliteFile f(d);
        auto number = [](const SqliteFile::Column &c) { if (c.type != SqliteFile::Column::Integer || c.number < 0 || c.number > 1000000000) throw SqliteFile::Damaged(); return int(c.number); };
        auto text = [&](const SqliteFile::Column &c) { if (c.type == SqliteFile::Column::Null) return QString(); const auto t = f.text(c, textLimit); if (!t) throw SqliteFile::Damaged(); return *t; };
        const QStringList tables = f.tables();
        auto has = [&](std::initializer_list<QString> all) { for (const auto &t : all) if (!tables.contains(t)) return false; return true; };
        struct Names { QString table; QStringList columns; } bookTable, chapterTable, verseTable;
        if (has({u"books"_s, u"chapters"_s, u"verses"_s})) {
            bookTable = {u"books"_s, {u"pk"_s, u"book_name"_s}};
            chapterTable = {u"chapters"_s, {u"pk"_s, u"book_id"_s, u"chapter_num"_s}};
            verseTable = {u"verses"_s, {u"chapter_id"_s, u"verse_num"_s, u"content"_s}};
        } else if (has({u"zbook"_s, u"zchapter"_s, u"zverse"_s})) {
            bookTable = {u"zbook"_s, {u"z_pk"_s, u"zbook_name"_s}};
            chapterTable = {u"zchapter"_s, {u"z_pk"_s, u"ztobook"_s, u"zchapter_number"_s}};
            verseTable = {u"zverse"_s, {u"ztochapter"_s, u"zverse_number"_s, u"zverse_content"_s}};
        } else throw Failure(K::BibleUnknown, name);

        QMap<int, std::pair<QString, QString>> books;
        struct Place { QString book; int number; };
        QHash<int, Place> chapters;
        QSet<std::pair<int, int>> seen;
        auto once = [&](int a, int c) { if (seen.contains({a, c})) throw SqliteFile::Damaged(); seen.insert({a, c}); };
        BibleCollector out;
        f.rows(bookTable.table, bookTable.columns, rowLimit, [&](const SqliteFile::Row &r) {
            const int k = number(r[0]);
            const auto *book = BibleBook::number(k);
            if (!book) throw SqliteFile::Damaged();
            books.insert(k, {book->code, text(r[1])});
        });
        for (const auto &[code, title] : std::as_const(books)) out.name(code, title);
        f.rows(chapterTable.table, chapterTable.columns, rowLimit, [&](const SqliteFile::Row &r) {
            const int book = number(r[1]), n = number(r[2]);
            if (!books.contains(book) || n < 1 || n > 200) throw SqliteFile::Damaged();
            once(book, n);
            chapters.insert(number(r[0]), {books[book].first, n});
        });
        seen.clear();
        f.rows(verseTable.table, verseTable.columns, rowLimit, [&](const SqliteFile::Row &r) {
            const int c = number(r[0]), v = number(r[1]);
            const auto at = chapters.constFind(c);
            if (at == chapters.constEnd() || v > 300) throw SqliteFile::Damaged();
            once(c, v);
            out.add(at->book, at->number, v, {}, text(r[2])); // a verse left empty by the translation is not kept
        });
        b.books = out.books;
    } catch (const SqliteFile::Damaged &) { throw Failure(K::ModuleDamaged, name);
    } catch (const SqliteFile::TooLarge &) { throw Failure(K::BibleTooLarge, name); }
    // The licence is not reliable, and `abbreviation` only names the slot in ProPresenter: both are left out.
    if (!metadata.isEmpty()) try {
        const auto x = XmlNode::parse(metadata);
        auto field = [&](const QString &k) { const auto *n = x->first(k); return n ? BibleCollector::clean(n->text).left(120) : QString(); };
        if (const QString n = field(u"name"_s); !n.isEmpty()) b.name = n;
        b.abbreviation = field(u"displayAbbreviation"_s);
    } catch (const Failure &) {}
    return b;
}

} // namespace amvon
