#include "Sqlite.h"
#include <QSet>
#include <QStringDecoder>

using namespace Qt::StringLiterals;

namespace amvon {

namespace {
quint32 big(QByteArrayView d, qsizetype at, int n)
{
    if (at < 0 || at + n > d.size()) throw SqliteFile::Damaged();
    quint32 v = 0;
    for (int i = 0; i < n; ++i) v = v << 8 | uchar(d[at + i]);
    return v;
}
qint64 varint(QByteArrayView d, qsizetype &at)
{
    quint64 v = 0;
    for (int i = 0; i < 9; ++i) {
        if (at >= d.size()) throw SqliteFile::Damaged();
        const uchar c = uchar(d[at++]);
        if (i == 8) return qint64(v << 8 | c);
        v = v << 7 | (c & 127);
        if (!(c & 128)) break;
    }
    return qint64(v);
}
/// The words of a column definition. Quoted ones come without their quotes.
struct Word { QString text; bool isQuoted = false; };
}

SqliteFile::SqliteFile(const QByteArray &d) : data(d)
{
    if (!isOne(data) || data.size() < 512) throw Damaged();
    pageSize = big(data, 16, 2);
    if (pageSize == 1) pageSize = 65536;
    usable = pageSize - uchar(data[20]);
    encoding = int(big(data, 56, 4));
    if (pageSize < 512 || (pageSize & (pageSize - 1)) || usable < 480) throw Damaged();
    if (encoding == 0) encoding = 1;
    if (encoding > 3) throw Damaged();
    QSet<quint32> seen;
    walk(1, 0, seen, [&](qint64, const Row &r) {
        if (r.size() < 5) throw Damaged();
        const auto type = text(r[0], 64), name = text(r[1], 4096);
        if (!type || !name) throw Damaged();
        if (type != u"table" || r[3].type != Column::Integer || r[4].type != Column::Text) return;
        const auto sql = text(r[4], 100000);
        if (!sql) throw Damaged();
        if (const auto t = parse(*sql, quint32(r[3].number))) found.insert(name->toLower(), *t);
    });
}
QByteArrayView SqliteFile::page(quint32 n) const
{
    const qsizetype at = (qsizetype(n) - 1) * pageSize;
    if (n < 1 || at + pageSize > data.size()) throw Damaged();
    return QByteArrayView(data).mid(at, usable);
}
void SqliteFile::walk(quint32 n, int depth, QSet<quint32> &seen, const Each &each) const
{
    if (depth > 20 || seen.contains(n)) throw Damaged();
    seen.insert(n);
    const QByteArrayView p = page(n);
    const qsizetype head = n == 1 ? 100 : 0;
    const int kind = uchar(p[head]);
    const qsizetype cells = big(p, head + 3, 2), first = head + (kind == 5 ? 12 : 8);
    if (kind != 5 && kind != 13) throw Damaged();
    for (qsizetype i = 0; i < cells; ++i) {
        qsizetype at = big(p, first + i * 2, 2);
        if (at < first + cells * 2) throw Damaged();
        if (kind == 5) { walk(big(p, at, 4), depth + 1, seen, each); continue; }
        const qint64 size = varint(p, at), row = varint(p, at);
        if (size < 0 || size > 1 << 20) throw Damaged();
        const qint64 most = usable - 35, least = (usable - 12) * 32 / 255 - 23, wanted = least + (size - least) % (usable - 4);
        const qint64 here = size <= most ? size : wanted <= most ? wanted : least;
        if (at + here > p.size()) throw Damaged();
        QByteArray payload(p.data() + at, here);
        if (here < size) {
            quint32 next = big(p, at + here, 4);
            while (payload.size() < size) {
                if (seen.contains(next)) throw Damaged();
                seen.insert(next);
                const QByteArrayView o = page(next);
                payload.append(o.mid(4, qMin<qsizetype>(usable - 4, size - payload.size())));
                next = big(o, 0, 4);
            }
        }
        each(row, record(payload));
    }
    if (kind == 5) walk(big(p, head + 8, 4), depth + 1, seen, each);
}
SqliteFile::Row SqliteFile::record(const QByteArray &d) const
{
    Row out;
    qsizetype at = 0;
    const qint64 head = varint(d, at);
    if (head < at || head > d.size()) throw Damaged();
    qsizetype body = head;
    while (at < head) {
        const qint64 kind = varint(d, at);
        Column c;
        qint64 n = 0;
        static constexpr int sizes[] = {0, 1, 2, 3, 4, 6, 8, 8, 0, 0};
        if (kind < 0 || kind == 10 || kind == 11) throw Damaged();
        if (kind < 10) n = sizes[kind]; else n = (kind - 12) / 2;
        if (n > d.size() - body) throw Damaged();
        if (kind >= 1 && kind <= 6) {
            qint64 v = qint8(d[body]);
            for (int i = 1; i < n; ++i) v = qint64(quint64(v) << 8 | uchar(d[body + i]));
            c.type = Column::Integer;
            c.number = v;
        } else if (kind == 7) c.type = Column::Real;
        else if (kind == 8 || kind == 9) { c.type = Column::Integer; c.number = kind - 8; }
        else if (kind >= 12) { c.type = kind % 2 ? Column::Text : Column::Blob; c.bytes = d.mid(body, n); }
        body += n;
        out.append(c);
    }
    return out;
}
std::optional<QString> SqliteFile::text(const Column &c, qsizetype limit) const
{
    if (c.type != Column::Text || c.bytes.size() > limit) return std::nullopt;
    QStringDecoder d(encoding == 1 ? QStringConverter::Utf8 : encoding == 2 ? QStringConverter::Utf16LE : QStringConverter::Utf16BE, QStringConverter::Flag::Stateless | QStringConverter::Flag::ConvertInitialBom);
    const QString s = d(c.bytes);
    return d.hasError() ? std::nullopt : std::optional(s);
}
std::optional<SqliteFile::Table> SqliteFile::parse(const QString &sql, quint32 root)
{
    const QString start = sql.left(200).simplified().toUpper();
    if (!start.startsWith(u"CREATE TABLE") && !start.startsWith(u"CREATE TEMP")) return std::nullopt; // a virtual table could run anything it likes
    // Split at the commas outside of any brackets and quotes.
    QList<QList<Word>> parts{{}};
    int depth = 0;
    qsizetype i = 0;
    QString after;
    while (i < sql.size()) {
        const QChar c = sql[i];
        if (c == u'-' && sql.mid(i, 2) == u"--") { while (i < sql.size() && sql[i] != u'\n') ++i; continue; }
        if (c == u'/' && sql.mid(i, 2) == u"/*") { const auto e = sql.indexOf(u"*/", i + 2); i = e < 0 ? sql.size() : e + 2; continue; }
        if (c == u'"' || c == u'\'' || c == u'`' || c == u'[') {
            const QChar closing = c == u'[' ? u']' : c;
            Word w{{}, true};
            for (++i; i < sql.size(); ++i) { if (sql[i] == closing) { if (i + 1 < sql.size() && sql[i + 1] == closing && c != u'[') ++i; else break; } w.text += sql[i]; }
            ++i;
            if (depth == 1) parts.last().append(w);
            continue;
        }
        if (c == u'(') { if (++depth == 2) parts.last().append({u"("_s}); ++i; continue; }
        if (c == u')') { if (--depth == 0) { after = sql.mid(i + 1).toUpper(); break; } if (depth == 1) parts.last().append({u")"_s}); ++i; continue; }
        if (c == u',' && depth == 1) { parts.append(QList<Word>()); ++i; continue; }
        if (c.isLetterOrNumber() || c == u'_' || c == u'$') { QString w; while (i < sql.size() && (sql[i].isLetterOrNumber() || sql[i] == u'_' || sql[i] == u'$')) w += sql[i++]; if (depth >= 1) parts.last().append({w}); continue; }
        ++i;
    }
    if (depth != 0 || after.simplified().contains(u"WITHOUT ROWID")) return std::nullopt;
    Table t;
    t.root = root;
    static const QSet<QString> rules{u"CONSTRAINT"_s, u"PRIMARY"_s, u"UNIQUE"_s, u"CHECK"_s, u"FOREIGN"_s};
    QList<bool> integers;
    for (const auto &p : parts) {
        if (p.isEmpty()) continue;
        auto is = [&](qsizetype k, const char16_t *w) { return k < p.size() && !p[k].isQuoted && !p[k].text.compare(QStringView(w), Qt::CaseInsensitive); };
        if (!p[0].isQuoted && rules.contains(p[0].text.toUpper())) {
            // PRIMARY KEY(pk) after the columns
            for (qsizetype k = 0; k + 4 < p.size() + 1; ++k) if (is(k, u"PRIMARY") && is(k + 1, u"KEY") && k + 4 < p.size() && p[k + 2].text == u"(" && p[k + 4].text == u")") if (const auto c = t.columns.indexOf(p[k + 3].text.toLower()); c >= 0 && integers[c]) t.rowid = int(c);
            continue;
        }
        for (const auto &w : p) if (!w.isQuoted && !w.text.compare(u"GENERATED"_s, Qt::CaseInsensitive)) return std::nullopt;
        const bool isInteger = is(1, u"INTEGER") && (p.size() == 2 || !p[2].text.compare(u"PRIMARY"_s, Qt::CaseInsensitive) || !p[2].text.compare(u"NOT"_s, Qt::CaseInsensitive));
        integers.append(isInteger);
        if (isInteger) for (qsizetype k = 2; k + 1 < p.size(); ++k) if (is(k, u"PRIMARY") && is(k + 1, u"KEY") && !is(k + 2, u"DESC")) t.rowid = int(t.columns.size());
        t.columns.append(p[0].text.toLower());
    }
    return t;
}
void SqliteFile::rows(const QString &table, const QStringList &columns, qsizetype limit, const std::function<void(const Row &)> &each) const
{
    const auto t = found.constFind(table.toLower());
    if (t == found.constEnd()) throw Damaged();
    QList<qsizetype> places;
    for (const auto &c : columns) { const auto i = t->columns.indexOf(c.toLower()); if (i < 0) throw Damaged(); places.append(i); }
    QSet<quint32> seen;
    qsizetype n = 0;
    walk(t->root, 0, seen, [&](qint64 id, const Row &r) {
        if (++n > limit) throw TooLarge();
        Row out;
        for (const auto i : places) {
            Column c = r.value(i);
            if (i == t->rowid) { c = {}; c.type = Column::Integer; c.number = id; }
            out.append(c);
        }
        each(out);
    });
}

} // namespace amvon
