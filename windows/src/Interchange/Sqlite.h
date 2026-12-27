#pragma once
#include <QByteArray>
#include <QHash>
#include <QStringList>
#include <QSet>
#include <functional>
#include <optional>

namespace amvon {

/// Reads the tables of an SQLite 3 file held in memory: no queries, no views, no code inside the file is ever run.
/// Everything the file says about itself is checked; a file that contradicts itself is damaged.
class SqliteFile {
public:
    struct Damaged {};
    struct TooLarge {};
    struct Column {
        enum Type { Null, Integer, Real, Text, Blob } type = Null;
        qint64 number = 0;
        QByteArray bytes;
    };
    using Row = QList<Column>;
    static bool isOne(const QByteArray &d) { return d.startsWith(QByteArrayView("SQLite format 3\0", 16)); }

    explicit SqliteFile(const QByteArray &data);
    /// Names of the real tables, in lower case.
    QStringList tables() const { return found.keys(); }
    /// Hands over the wanted columns of every row, in the order of the file.
    void rows(const QString &table, const QStringList &columns, qsizetype limit, const std::function<void(const Row &)> &each) const;
    /// Text of a column, whatever encoding the file uses. Nothing if it is no text or longer than `limit`.
    std::optional<QString> text(const Column &c, qsizetype limit) const;
private:
    struct Table { quint32 root = 0; QStringList columns; int rowid = -1; };
    using Each = std::function<void(qint64, const Row &)>;
    void walk(quint32 page, int depth, QSet<quint32> &seen, const Each &each) const;
    Row record(const QByteArray &payload) const;
    QByteArrayView page(quint32 n) const;
    static std::optional<Table> parse(const QString &sql, quint32 root);
    QByteArray data;
    qsizetype pageSize = 0, usable = 0;
    int encoding = 1;
    QHash<QString, Table> found;
};

} // namespace amvon
