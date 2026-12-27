#pragma once
#include "Work.h"
#include <QDateTime>
#include <QFile>
#include <QHash>
#include <QSaveFile>
#include <QSet>

namespace amvon {

/// Unpacks “deflate” data without trusting it. Errors are reported by the return value, never by reading past the end.
class Inflater {
public:
    using Source = std::function<QByteArray()>;             ///< more data, empty at the end
    using Sink = std::function<void(const char *, qsizetype)>;
    /// False if the data is damaged or cut off.
    bool run(const Source &source, const Sink &sink);
    /// Where the last block begins and where it ends, in bits, once it ran.
    qint64 lastBlock = 0, end = 0;
private:
    struct Codes { quint16 count[16], symbol[288], quick[1024]; bool build(const quint8 *lengths, int n); };
    bool need(int n);
    int bits(int n);
    int decode(const Codes &c);
    bool block(const Codes &lengths, const Codes &distances);
    bool readCodes(Codes &lengths, Codes &distances);
    void put(uchar c);
    void flush(bool all);

    const Source *source = nullptr;
    const Sink *sink = nullptr;
    QByteArray input, window;
    qsizetype at = 0, filled = 0, sent = 0;
    qint64 taken = 0;
    quint64 hold = 0;
    int held = 0;
    bool failed = false;
};
/// Raw “deflate” data of one piece of a longer stream. `isLast` ends the stream.
QByteArray deflated(const QByteArray &piece, bool isLast);
quint32 crc32(quint32 crc, const char *data, qsizetype size);

struct ZipEntry {
    QString name;
    qint64 size = 0, packed = 0;
    quint32 crc = 0;
    int method = 0;
    bool encrypted = false, isLink = false;
    qint64 offset = 0;
    bool isDirectory() const { return name.endsWith(u'/'); }
    /// The entry's path if it stays inside the folder it is unpacked to.
    QString safePath() const;
};

/// Reads ZIP files without trusting them: sizes, offsets, paths and checksums are all verified, and links are refused.
class ZipReader {
    Q_DISABLE_COPY_MOVE(ZipReader)
public:
    struct Limits {
        /// `ratio` applies to entries that unpack to more than 16 MB.
        qint64 entries = 50000, memoryEntry = qint64(512) << 20, fileEntry = qint64(64) << 30, total = qint64(128) << 30, ratio = 300;
    };
    explicit ZipReader(const QString &path);
    ZipReader(const QString &path, const Limits &limits);
    explicit ZipReader(const QByteArray &data);
    ZipReader(const QByteArray &data, const Limits &limits);

    const QList<ZipEntry> &entries() const { return list; }
    const ZipEntry *entry(const QString &name) const { const auto i = index.constFind(name); return i == index.constEnd() ? nullptr : &list[*i]; }
    /// Refuses archives with a path that leaves the folder, before anything is written.
    void checkPaths() const;
    QByteArray data(const QString &name) const;
    QByteArray data(const ZipEntry &e) const;
    /// Unpacks to a file; nothing is left behind if the entry turns out to be damaged.
    void extract(const ZipEntry &e, const QString &path, const StopSign &sign = {}) const;

    /// Nothing if the path leaves its folder.
    static QString safePath(const QString &name);
    /// Below `folder`, with names this computer can keep.
    static QString place(const QString &folder, const QString &safePath);
private:
    void open();
    QByteArray part(qint64 from, qint64 length) const;
    void unpack(const ZipEntry &e, const Inflater::Sink &sink) const;
    mutable std::unique_ptr<QFile> file;
    QByteArray memory;
    Limits limits;
    qint64 length = 0;
    QList<ZipEntry> list;
    QHash<QString, qsizetype> index;
};

/// Writes a ZIP next to its destination and moves it into place only when it is complete.
class ZipWriter {
    Q_DISABLE_COPY_MOVE(ZipWriter)
public:
    explicit ZipWriter(const QString &path);
    void add(const QByteArray &data, const QString &name);
    void addFile(const QString &path, const QString &name, const StopSign &sign = {});
    void finish();
private:
    struct Record { QByteArray name; quint32 crc; qint64 packed, size, offset; quint16 method; quint32 time; };
    void add(const QString &name, qint64 expected, const QDateTime &date, const std::function<QByteArray()> &next);
    void write(const QByteArray &d);
    QSaveFile out;
    QList<Record> records;
    QSet<QString> names;
    qint64 position = 0;
};

} // namespace amvon
