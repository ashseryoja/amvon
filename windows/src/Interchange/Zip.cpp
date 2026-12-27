#include "Zip.h"
#include "Core/Workspace.h"
#include "Xml.h"
#include <QDir>
#include <QFileInfo>
#include <QStringDecoder>
#include <array>
#include <cstring>

using namespace Qt::StringLiterals;

namespace amvon {

// MARK: Checksum
quint32 crc32(quint32 crc, const char *data, qsizetype size)
{
    static const auto table = [] {
        std::array<std::array<quint32, 256>, 8> t{};
        for (quint32 i = 0; i < 256; ++i) { quint32 c = i; for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; t[0][i] = c; }
        for (quint32 i = 0; i < 256; ++i) for (size_t k = 1; k < 8; ++k) t[k][i] = (t[k - 1][i] >> 8) ^ t[0][t[k - 1][i] & 255];
        return t;
    }();
    auto p = reinterpret_cast<const uchar *>(data);
    crc = ~crc;
    for (; size >= 8; size -= 8, p += 8) {
        const quint32 a = crc ^ (quint32(p[0]) | quint32(p[1]) << 8 | quint32(p[2]) << 16 | quint32(p[3]) << 24);
        crc = table[7][a & 255] ^ table[6][(a >> 8) & 255] ^ table[5][(a >> 16) & 255] ^ table[4][a >> 24] ^ table[3][p[4]] ^ table[2][p[5]] ^ table[1][p[6]] ^ table[0][p[7]];
    }
    for (; size > 0; --size) crc = (crc >> 8) ^ table[0][(crc ^ *p++) & 255];
    return ~crc;
}

// MARK: Deflate
namespace {
constexpr int windowSize = 32768, roomFor = 262144;
constexpr quint16 lengthBase[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
constexpr quint8 lengthExtra[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
constexpr quint16 distanceBase[] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
constexpr quint8 distanceExtra[] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
}
bool Inflater::Codes::build(const quint8 *lengths, int n)
{
    std::memset(this, 0, sizeof *this);
    for (int i = 0; i < n; ++i) ++count[lengths[i]];
    if (count[0] == n) return true; // no codes: an error only once one is needed
    count[0] = 0;
    int left = 1;
    for (int l = 1; l < 16; ++l) { left = left * 2 - count[l]; if (left < 0) return false; }
    quint16 first[16] = {}, code[16] = {};
    for (int l = 1; l < 15; ++l) first[l + 1] = quint16(first[l] + count[l]);
    for (int l = 1, c = 0; l < 16; ++l) { c = (c + (l > 1 ? count[l - 1] : 0)) << 1; code[l] = quint16(c); }
    for (int i = 0; i < n; ++i) {
        const int l = lengths[i];
        if (!l) continue;
        symbol[first[l]++] = quint16(i);
        const int c = code[l]++;
        if (l > 10) continue;
        // The first bit of a code comes first in the data.
        int turned = 0;
        for (int b = 0; b < l; ++b) if (c >> b & 1) turned |= 1 << (l - 1 - b);
        for (int k = turned; k < 1024; k += 1 << l) quick[k] = quint16(i << 4 | l);
    }
    return true;
}
bool Inflater::need(int n)
{
    while (held < n) {
        if (at == input.size()) {
            input = (*source)();
            at = 0;
            if (input.isEmpty()) return false;
        }
        hold |= quint64(uchar(input[at++])) << held;
        held += 8;
        ++taken;
    }
    return true;
}
int Inflater::bits(int n)
{
    if (n == 0) return 0;
    if (!need(n)) { failed = true; return 0; }
    const int v = int(hold & ((quint64(1) << n) - 1));
    hold >>= n;
    held -= n;
    return v;
}
int Inflater::decode(const Codes &c)
{
    need(15); // near the end there may be fewer
    if (const int q = c.quick[hold & 1023]; q && (q & 15) <= held) { hold >>= q & 15; held -= q & 15; return q >> 4; }
    int code = 0, first = 0, index = 0;
    for (int l = 1; l < 16 && l <= held; ++l) {
        code |= int(hold >> (l - 1) & 1);
        const int n = c.count[l];
        if (code - n < first) { hold >>= l; held -= l; return c.symbol[index + (code - first)]; }
        index += n;
        first = (first + n) << 1;
        code <<= 1;
    }
    failed = true;
    return -1;
}
void Inflater::flush(bool all)
{
    if (filled > sent) (*sink)(window.constData() + sent, filled - sent);
    sent = filled;
    if (all || filled < windowSize + roomFor) return;
    std::memmove(window.data(), window.constData() + filled - windowSize, windowSize);
    filled = sent = windowSize;
}
inline void Inflater::put(uchar c) { window.data()[filled++] = char(c); if (filled == windowSize + roomFor) flush(false); }
bool Inflater::block(const Codes &lengths, const Codes &distances)
{
    while (true) {
        const int s = decode(lengths);
        if (failed) return false;
        if (s < 256) { put(uchar(s)); continue; }
        if (s == 256) return true;
        if (s > 285) return false;
        int n = lengthBase[s - 257] + bits(lengthExtra[s - 257]);
        const int d = decode(distances);
        if (failed || d > 29) return false;
        const int back = distanceBase[d] + bits(distanceExtra[d]);
        if (failed || back > filled) return false;
        while (n--) put(uchar(window.constData()[filled - back]));
    }
}
bool Inflater::readCodes(Codes &lengths, Codes &distances)
{
    static constexpr quint8 order[] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    const int nl = bits(5) + 257, nd = bits(5) + 1, nc = bits(4) + 4;
    if (failed || nl > 286 || nd > 30) return false;
    quint8 l[320] = {};
    for (int i = 0; i < nc; ++i) l[order[i]] = quint8(bits(3));
    Codes c;
    if (failed || !c.build(l, 19)) return false;
    std::memset(l, 0, sizeof l);
    for (int i = 0; i < nl + nd;) {
        const int s = decode(c);
        if (failed) return false;
        if (s < 16) { l[i++] = quint8(s); continue; }
        if (s == 16 && i == 0) return false;
        const quint8 v = s == 16 ? l[i - 1] : quint8(0);
        const int n = s == 16 ? 3 + bits(2) : s == 17 ? 3 + bits(3) : 11 + bits(7);
        if (failed || i + n > nl + nd) return false;
        for (int k = 0; k < n; ++k) l[i++] = v;
    }
    return l[256] && lengths.build(l, nl) && distances.build(l + nl, nd);
}
bool Inflater::run(const Source &from, const Sink &to)
{
    source = &from;
    sink = &to;
    window.resize(windowSize + roomFor);
    static const auto fixed = [] {
        quint8 l[288];
        for (int i = 0; i < 288; ++i) l[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
        auto c = std::make_unique<std::pair<Codes, Codes>>();
        c->first.build(l, 288);
        for (int i = 0; i < 30; ++i) l[i] = 5;
        c->second.build(l, 30);
        return c;
    }();
    for (bool isLast = false; !isLast;) {
        lastBlock = taken * 8 - held;
        isLast = bits(1);
        const int kind = bits(2);
        if (failed) return false;
        if (kind == 0) {
            bits(held % 8);
            const int n = bits(16), check = bits(16);
            if (failed || (n ^ 0xFFFF) != check) return false;
            for (int i = 0; i < n; ++i) { const int c = bits(8); if (failed) return false; put(uchar(c)); }
        } else if (kind == 1) { if (!block(fixed->first, fixed->second)) return false; }
        else if (kind == 2) { auto c = std::make_unique<std::pair<Codes, Codes>>(); if (!readCodes(c->first, c->second) || !block(c->first, c->second)) return false; }
        else return false;
    }
    end = taken * 8 - held;
    flush(true);
    return true;
}
QByteArray deflated(const QByteArray &piece, bool isLast)
{
    // Qt packs a whole piece with a header and a checksum around it.
    const QByteArray whole = qCompress(piece, 6);
    QByteArray raw = whole.mid(6, whole.size() - 10);
    if (isLast) return raw;
    // The last block of this piece must not end the stream: its mark is taken away, and an empty block fills up to a whole byte.
    Inflater i;
    bool given = false;
    if (!i.run([&] { return std::exchange(given, true) ? QByteArray() : raw; }, [](const char *, qsizetype) {})) return {};
    raw[i.lastBlock / 8] = char(raw[i.lastBlock / 8] & ~(1 << (i.lastBlock % 8)));
    if (i.end % 8) raw[i.end / 8] = char(raw[i.end / 8] & ((1 << (i.end % 8)) - 1));
    const auto used = (i.end + 7) / 8, wanted = (i.end + 3 + 7) / 8;
    raw.resize(used);
    raw.append(QByteArray(wanted - used, '\0'));
    raw.append(QByteArray::fromRawData("\0\0\xFF\xFF", 4));
    return raw;
}

// MARK: Reading
QString ZipEntry::safePath() const { return ZipReader::safePath(name); }
QString ZipReader::safePath(const QString &name)
{
    const QString s = QString(name).replace(u'\\', u'/');
    if (s.isEmpty() || s.toUtf8().size() > 1024 || s.startsWith(u'/') || s.contains(QChar(0))) return {};
    QStringList parts = s.split(u'/', Qt::SkipEmptyParts);
    parts.removeAll(u"."_s);
    if (parts.isEmpty() || parts.contains(u"..") || (parts[0].size() >= 2 && parts[0][1] == u':' && parts[0][0].toUpper() >= u'A' && parts[0][0].toUpper() <= u'Z')) return {};
    // Windows leaves out dots and spaces at the end of a name, so “.. ” is “..” there.
    for (const auto &p : parts) { QString bare = p; while (bare.endsWith(u' ') || bare.endsWith(u'.')) bare.chop(1); if (bare.isEmpty() || p.toUtf8().size() > 255) return {}; }
    return parts.join(u'/');
}
QString ZipReader::place(const QString &folder, const QString &safePath)
{
    QString out = folder;
    for (const auto &p : safePath.split(u'/')) out += u'/' + files::safeName(p);
    return out;
}
namespace {
/// Names are UTF-8, or in the code page of the computer that made the archive, which it does not say.
QString entryName(const QByteArray &raw)
{
    QStringDecoder d(QStringConverter::Utf8);
    const QString s = d(raw);
    if (!d.hasError()) return s;
    int runs = 0, frames = 0;
    for (qsizetype i = 0; i < raw.size(); ++i) {
        const uchar c = uchar(raw[i]);
        if (c < 0x80) continue;
        if (i > 0 && uchar(raw[i - 1]) >= 0x80) ++runs;
        if (c >= 0xB0 && c <= 0xDF) ++frames; // lines and boxes in the code pages of DOS, letters in that of Windows
    }
    return decodePage(raw, runs == 0 ? 437 : frames > 0 ? 1251 : 866);
}
struct Bytes {
    const QByteArray &d;
    qint64 u16(qint64 at) const { return at >= 0 && at + 2 <= d.size() ? qint64(uchar(d[at])) | qint64(uchar(d[at + 1])) << 8 : -1; }
    qint64 u32(qint64 at) const { const qint64 a = u16(at), b = u16(at + 2); return a < 0 || b < 0 ? -1 : a | b << 16; }
    qint64 u64(qint64 at) const { const qint64 a = u32(at), b = u32(at + 4); return a < 0 || b < 0 || b >= qint64(1) << 31 ? -1 : a | b << 32; }
};
constexpr qint64 all32 = 0xFFFFFFFF;
}
ZipReader::ZipReader(const QString &path) : ZipReader(path, Limits()) {}
ZipReader::ZipReader(const QByteArray &data) : ZipReader(data, Limits()) {}
ZipReader::ZipReader(const QString &path, const Limits &l) : file(std::make_unique<QFile>(path)), limits(l)
{
    if (!file->open(QIODevice::ReadOnly)) throw Failure(Failure::Kind::Missing, QFileInfo(path).fileName());
    length = file->size();
    open();
}
ZipReader::ZipReader(const QByteArray &d, const Limits &l) : memory(d), limits(l), length(d.size()) { open(); }
QByteArray ZipReader::part(qint64 from, qint64 n) const
{
    if (from < 0 || n <= 0 || from >= length) return {};
    n = qMin(n, length - from);
    if (!file) return memory.mid(from, n);
    return file->seek(from) ? file->read(n) : QByteArray();
}
void ZipReader::open()
{
    using K = Failure::Kind;
    // End record: the last one within the longest allowed comment.
    const qint64 tailAt = qMax<qint64>(0, length - 65557 - 76);
    const QByteArray tail = part(tailAt, length - tailAt);
    const Bytes t{tail};
    qint64 p = tail.size() - 22;
    while (p >= 0 && t.u32(p) != 0x06054b50) --p;
    if (p < 0) throw Failure(K::NotAnArchive);
    const qint64 end = tailAt + p;
    qint64 count = t.u16(p + 10), dirSize = t.u32(p + 12), dir = t.u32(p + 16);
    if (t.u32(p - 20) == 0x07064b50) {
        qint64 z = t.u64(p - 12);
        QByteArray big = part(z, 56);
        if (Bytes{big}.u32(0) != 0x06064b50) big = part(end - 20 - 56, 56); // some writers store a wrong offset
        if (const Bytes b{big}; b.u32(0) == 0x06064b50) { count = b.u64(32); dirSize = b.u64(40); dir = b.u64(48); }
    }
    if (count < 0 || count > limits.entries) throw Failure(K::ArchiveTooLarge, u"The list of files"_s);
    if (count > 0 && Bytes{part(dir, 4)}.u32(0) != 0x02014b50) dir = end - dirSize;
    if (count > 0 && (dir < 0 || dir >= end)) throw Failure(K::NotAnArchive);
    if (count > 0 && end - dir > qint64(256) << 20) throw Failure(K::ArchiveTooLarge, u"The list of files"_s);
    const QByteArray d = count > 0 ? part(dir, end - dir) : QByteArray();
    const Bytes b{d};
    qint64 at = 0, total = 0;
    for (qint64 i = 0; i < count; ++i) {
        if (b.u32(at) != 0x02014b50) throw Failure(K::NotAnArchive);
        const qint64 flags = b.u16(at + 8), nameLength = b.u16(at + 28), extraLength = b.u16(at + 30), commentLength = b.u16(at + 32);
        if (flags < 0 || nameLength < 0 || extraLength < 0 || commentLength < 0 || at + 46 + nameLength + extraLength + commentLength > d.size()) throw Failure(K::NotAnArchive);
        const QByteArray raw = d.mid(at + 46, nameLength);
        ZipEntry e;
        e.name = entryName(raw);
        e.packed = b.u32(at + 20);
        e.size = b.u32(at + 24);
        e.offset = b.u32(at + 42);
        for (qint64 x = at + 46 + nameLength, xEnd = x + extraLength; x + 4 <= xEnd;) {
            const qint64 id = b.u16(x), n = b.u16(x + 2);
            if (id == 1) {
                qint64 q = x + 4;
                if (e.size == all32) { e.size = b.u64(q); q += 8; }
                if (e.packed == all32) { e.packed = b.u64(q); q += 8; }
                if (e.offset == all32) e.offset = b.u64(q);
            } else if (id == 0x7075 && n > 5 && x + 4 + n <= xEnd && uchar(d[x + 4]) == 1 && b.u32(x + 5) == qint64(crc32(0, raw.constData(), raw.size()))) {
                // The name once more in UTF-8, beside the one in an old code page.
                QStringDecoder c(QStringConverter::Utf8);
                const QString s = c(QByteArrayView(d).mid(x + 9, n - 5));
                if (!c.hasError()) e.name = s;
            }
            x += 4 + n;
        }
        if (e.size < 0 || e.packed < 0 || e.offset < 0 || e.offset >= length) throw Failure(K::ArchiveDamaged, e.name);
        if (e.size > limits.fileEntry || (total += e.size) > limits.total) throw Failure(K::ArchiveTooLarge, e.name);
        if (e.size >= qint64(16) << 20 && e.size / qMax<qint64>(e.packed, 1) > limits.ratio) throw Failure(K::ArchiveTooLarge, e.name);
        const qint64 maker = b.u16(at + 4) >> 8;
        e.crc = quint32(b.u32(at + 16));
        e.method = int(b.u16(at + 10));
        e.encrypted = flags & 1;
        e.isLink = (maker == 3 || maker == 19) && (b.u32(at + 38) >> 16 & 0xF000) == 0xA000;
        if (!index.contains(e.name)) index.insert(e.name, list.size());
        list.append(e);
        at += 46 + nameLength + extraLength + commentLength;
    }
}
void ZipReader::checkPaths() const { for (const auto &e : list) if (e.isLink || e.safePath().isEmpty()) throw Failure(Failure::Kind::UnsafePath, e.name); }
QByteArray ZipReader::data(const QString &name) const
{
    const auto *e = entry(name);
    if (!e) throw Failure(Failure::Kind::ArchiveMissing, name);
    return data(*e);
}
QByteArray ZipReader::data(const ZipEntry &e) const
{
    if (e.size > limits.memoryEntry) throw Failure(Failure::Kind::ArchiveTooLarge, e.name);
    QByteArray out;
    out.reserve(qMin<qint64>(e.size, 8 << 20));
    unpack(e, [&](const char *p, qsizetype n) { out.append(p, n); });
    return out;
}
void ZipReader::extract(const ZipEntry &e, const QString &path, const StopSign &sign) const
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) throw Failure(Failure::Kind::Disk, f.errorString());
    unpack(e, [&](const char *p, qsizetype n) { sign.check(); if (f.write(p, n) != n) throw Failure(Failure::Kind::Disk, f.errorString()); });
    if (!f.commit()) throw Failure(Failure::Kind::Disk, f.errorString());
}
void ZipReader::unpack(const ZipEntry &e, const Inflater::Sink &sink) const
{
    using K = Failure::Kind;
    if (e.encrypted) throw Failure(K::Encrypted, e.name);
    const QByteArray head = part(e.offset, 30);
    const Bytes h{head};
    if (head.size() < 30 || h.u32(0) != 0x04034b50) throw Failure(K::ArchiveDamaged, e.name);
    const qint64 start = e.offset + 30 + h.u16(26) + h.u16(28), stop = start + e.packed;
    if (e.packed > length || stop > length) throw Failure(K::ArchiveDamaged, e.name);
    quint32 crc = 0;
    qint64 written = 0, at = start;
    auto emitted = [&](const char *p, qsizetype n) {
        written += n;
        if (written > e.size) throw Failure(K::ArchiveTooLarge, e.name); // unpacks to more than it declared
        crc = crc32(crc, p, n);
        sink(p, n);
    };
    auto next = [&] { const QByteArray d = part(at, qMin<qint64>(1 << 20, stop - at)); at += d.size(); return d; };
    if (e.method == 0) {
        if (e.packed != e.size) throw Failure(K::ArchiveDamaged, e.name);
        for (QByteArray d = next(); !d.isEmpty(); d = next()) emitted(d.constData(), d.size());
    } else if (e.method == 8) { if (!Inflater().run(next, emitted)) throw Failure(K::ArchiveDamaged, e.name); }
    else throw Failure(K::Unsupported, e.name);
    if (written != e.size || crc != e.crc) throw Failure(K::ArchiveDamaged, e.name);
}

// MARK: Writing
namespace {
struct Out {
    QByteArray d;
    Out &u16(quint64 v) { return put(v, 2); }
    Out &u32(quint64 v) { return put(v, 4); }
    Out &u64(quint64 v) { return put(v, 8); }
    Out &put(quint64 v, int n) { for (int i = 0; i < n; ++i) d.append(char(v >> (8 * i) & 255)); return *this; }
};
quint32 dosTime(const QDateTime &d)
{
    const QDate a = d.date();
    const QTime t = d.time();
    return quint32(qBound(0, a.year() - 1980, 127) << 9 | a.month() << 5 | a.day()) << 16 | quint32(t.hour() << 11 | t.minute() << 5 | t.second() / 2);
}
/// Already compressed kinds of file, which are stored as they are.
bool isPacked(const QString &name)
{
    static const QSet<QString> kinds{u"jpg"_s, u"jpeg"_s, u"png"_s, u"gif"_s, u"heic"_s, u"webp"_s, u"mp4"_s, u"mov"_s, u"m4v"_s, u"avi"_s, u"mkv"_s, u"mp3"_s, u"m4a"_s, u"aac"_s, u"flac"_s, u"zip"_s, u"pdf"_s, u"docx"_s, u"pptx"_s};
    return kinds.contains(QFileInfo(name).suffix().toLower());
}
}
ZipWriter::ZipWriter(const QString &path) : out(path)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    if (!out.open(QIODevice::WriteOnly)) throw Failure(Failure::Kind::Disk, out.errorString());
}
void ZipWriter::write(const QByteArray &d) { if (out.write(d) != d.size()) throw Failure(Failure::Kind::Disk, out.errorString()); }
void ZipWriter::add(const QByteArray &data, const QString &name)
{
    qsizetype at = 0;
    add(name, data.size(), QDateTime::currentDateTime(), [&] { const QByteArray d = data.mid(at, 4 << 20); at += d.size(); return d; });
}
void ZipWriter::addFile(const QString &path, const QString &name, const StopSign &sign)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) throw Failure(Failure::Kind::Missing, QFileInfo(path).fileName());
    add(name, f.size(), QFileInfo(path).lastModified(), [&] { sign.check(); const QByteArray d = f.read(4 << 20); if (d.isEmpty() && f.error() != QFile::NoError) throw Failure(Failure::Kind::Disk, f.errorString()); return d; });
}
void ZipWriter::add(const QString &name, qint64 expected, const QDateTime &date, const std::function<QByteArray()> &next)
{
    if (ZipReader::safePath(name) != name) throw Failure(Failure::Kind::UnsafePath, name);
    if (names.contains(name)) throw Failure(Failure::Kind::ArchiveDamaged, name);
    names.insert(name);
    const quint16 method = expected == 0 || isPacked(name) ? 0 : 8;
    const QByteArray n = name.toUtf8();
    const qint64 offset = position;
    const quint32 time = dosTime(date);
    // Room for 64-bit sizes is always reserved, so the header can be completed after the data is known.
    auto header = [&](quint32 crc, qint64 packed, qint64 size) {
        Out h;
        h.u32(0x04034b50).u16(45).u16(0x0800).u16(method).u32(time).u32(crc).u32(all32).u32(all32).u16(quint64(n.size())).u16(20);
        h.d.append(n);
        h.u16(1).u16(16).u64(quint64(size)).u64(quint64(packed));
        return h.d;
    };
    const QByteArray placeholder = header(0, 0, 0);
    write(placeholder);
    position += placeholder.size();
    quint32 crc = 0;
    qint64 size = 0, packed = 0;
    for (QByteArray d = next(); !d.isEmpty();) {
        size += d.size();
        crc = crc32(crc, d.constData(), d.size());
        const QByteArray then = next(), p = method ? deflated(d, then.isEmpty()) : d;
        write(p);
        packed += p.size();
        d = then;
    }
    if (method && !size) { write(QByteArray::fromRawData("\x03\0", 2)); packed = 2; } // the file has become empty since
    position += packed;
    if (!out.seek(offset)) throw Failure(Failure::Kind::Disk, out.errorString());
    write(header(crc, packed, size));
    if (!out.seek(position)) throw Failure(Failure::Kind::Disk, out.errorString());
    records.append({n, crc, packed, size, offset, method, time});
}
void ZipWriter::finish()
{
    const qint64 start = position;
    Out dir;
    for (const auto &r : records) {
        const bool big = r.size >= all32 || r.packed >= all32 || r.offset >= all32;
        auto v = [&](qint64 x) { return quint64(big ? all32 : x); };
        dir.u32(0x02014b50).u16(45).u16(45).u16(0x0800).u16(r.method).u32(r.time).u32(r.crc).u32(v(r.packed)).u32(v(r.size)).u16(quint64(r.name.size())).u16(big ? 28 : 0).u16(0).u16(0).u16(0).u32(0).u32(v(r.offset));
        dir.d.append(r.name);
        if (big) dir.u16(1).u16(24).u64(quint64(r.size)).u64(quint64(r.packed)).u64(quint64(r.offset));
    }
    const qint64 size = dir.d.size();
    const bool big = records.size() >= 0xFFFF || start >= all32;
    if (big) {
        const auto n = quint64(records.size());
        dir.u32(0x06064b50).u64(44).u16(45).u16(45).u32(0).u32(0).u64(n).u64(n).u64(quint64(size)).u64(quint64(start));
        dir.u32(0x07064b50).u32(0).u64(quint64(start + size)).u32(1);
    }
    const quint64 n = big ? 0xFFFF : quint64(records.size());
    dir.u32(0x06054b50).u16(0).u16(0).u16(n).u16(n).u32(quint64(big ? all32 : size)).u32(quint64(big ? all32 : start)).u16(0);
    write(dir.d);
    if (!out.commit()) throw Failure(Failure::Kind::Disk, out.errorString());
}

} // namespace amvon
