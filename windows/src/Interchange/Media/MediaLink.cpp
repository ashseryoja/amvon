#include "MediaLink.h"
#include "Interchange/Files/Documents.h"
#include "Core/Workspace.h"
#include "Render/SystemPicture.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QtEndian>
#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace amvon {

MediaKind mediaKind(const QString &ending)
{
    static const QSet<QString> images{u"jpg"_s, u"jpeg"_s, u"png"_s, u"gif"_s, u"heic"_s, u"heif"_s, u"tif"_s, u"tiff"_s, u"bmp"_s, u"webp"_s, u"psd"_s, u"pdf"_s, u"svg"_s};
    static const QSet<QString> videos{u"mp4"_s, u"mov"_s, u"m4v"_s, u"avi"_s, u"mkv"_s, u"mpg"_s, u"mpeg"_s, u"wmv"_s, u"webm"_s, u"mts"_s};
    static const QSet<QString> sounds{u"mp3"_s, u"m4a"_s, u"wav"_s, u"aif"_s, u"aiff"_s, u"aac"_s, u"flac"_s, u"ogg"_s, u"caf"_s, u"wma"_s};
    const QString e = ending.toLower();
    return images.contains(e) ? MediaKind::Image : videos.contains(e) ? MediaKind::Video : sounds.contains(e) ? MediaKind::Audio : MediaKind::Other;
}
QString title(MediaKind k) { return k == MediaKind::Image ? u"Picture"_s : k == MediaKind::Video ? u"Video"_s : k == MediaKind::Audio ? u"Audio"_s : u"File"_s; }
QString symbol(MediaKind k) { return k == MediaKind::Image ? u"photo"_s : k == MediaKind::Video ? u"film"_s : k == MediaKind::Audio ? u"waveform"_s : u"doc"_s; }
QString title(MediaSearch::Quality q) { return q == MediaSearch::Quality::Confirmed ? u"Name and size match"_s : q == MediaSearch::Quality::SameName ? u"Same name"_s : u"Similar name"_s; }

/// A path of Windows inside an address keeps a slash in front of its drive on other systems.
QString MediaReference::path() const
{
    const QString p = url.toLocalFile();
    static const QRegularExpression drive(u"^/[A-Za-z]:/"_s);
    return p.contains(drive) ? p.mid(1) : p;
}
static QString ending(const QUrl &u) { return QFileInfo(u.fileName()).suffix(); }

namespace medialink {

static const QByteArray marker = "file:", rtf = "{\\rtf";
static bool mayHold(const QByteArray &d) { return d.size() > 8 && !d.startsWith(rtf) && d.contains(marker); }

/// A stored location: field 1 is an absolute file address, field 3 the system it was written on.
static std::optional<QUrl> location(const WireMessage &m)
{
    const auto s = m.string(1);
    if (!s || !s->startsWith(u"file:") || !(m.has(3) || m.has(4) || m.has(5) || m.fields.size() == 1)) return std::nullopt;
    const QUrl u(*s);
    return u.isValid() ? u : QUrl::fromLocalFile(s->mid(s->startsWith(u"file://") ? 7 : 5));
}
static MediaReference described(const WireMessage &m, const QUrl &u)
{
    MediaReference r;
    r.url = u;
    r.kind = mediaKind(ending(u));
    if (const auto p = m.message(4)) { r.root = int(p->integer(1).value_or(0)); r.below = p->string(2).value_or(QString()); }
    return r;
}

QList<MediaReference> references(const WireMessage &top)
{
    QList<MediaReference> found;
    QHash<QUrl, qsizetype> place;
    auto add = [&](const MediaReference &r) {
        if (const auto i = place.constFind(r.url); i != place.constEnd()) {
            auto &old = found[*i];
            if (!old.pixels && r.pixels) old = r;
        } else { place.insert(r.url, found.size()); found.append(r); }
    };
    std::function<void(const WireMessage &, int)> walk = [&](const WireMessage &m, int depth) {
        if (const auto file = m.message(2)) if (const auto u = location(*file)) {
            auto r = described(*file, *u);
            if (m.has(6)) r.kind = MediaKind::Video; else if (m.has(4)) r.kind = MediaKind::Audio; else if (m.has(5)) r.kind = MediaKind::Image;
            auto size = m.at({5, 1, 5});
            if (!size) size = m.at({6, 1, 5});
            if (size && size->real(1).value_or(0) > 0) r.pixels = ProSize{size->real(1).value_or(0), size->real(2).value_or(0)};
            if (const auto t = m.at({6, 3}); t && t->real(11)) r.duration = t->real(11);
            else if (const auto s = m.at({4, 2}); s && s->real(11)) r.duration = s->real(11);
            add(r);
        }
        if (const auto u = location(m)) { add(described(m, *u)); return; }
        if (depth > 60) return;
        for (const auto &f : m.fields) if (f.value.type == WireMessage::Value::Bytes && mayHold(f.value.bytes)) if (const auto c = WireMessage::parse(f.value.bytes)) walk(*c, depth + 1);
    };
    walk(top, 0);
    return found;
}
static bool isApart(int field) { return field >= 11 && field <= 13; } // arrangements, groups and cues live in lists of their own
QList<MediaReference> references(const ProPresentation &p)
{
    QList<MediaReference> out;
    QSet<QUrl> seen;
    auto add = [&](const QList<MediaReference> &l) { for (const auto &r : l) if (!seen.contains(r.url)) { seen.insert(r.url); out.append(r); } };
    for (const auto &c : p.cues) add(references(c.raw));
    WireMessage rest;
    for (const auto &f : p.raw.fields) if (!isApart(f.number)) rest.fields.append(f);
    add(references(rest));
    return out;
}
QList<MediaReference> references(const QByteArray &data, const QString &name)
{
    const auto m = WireMessage::parse(data);
    if (!m) throw Failure(Failure::Kind::Unreadable, name);
    return data.contains(marker) ? references(*m) : QList<MediaReference>();
}

/// Writes a location the way ProPresenter does. The second, relative form is added only for folders where it was seen in real files.
static void set(const QUrl &u, WireMessage &m)
{
    ProMedia file;
    file.setUrl(u);
    m.setString(1, file.raw.message(2)->string(1)); m.setInt(3, file.raw.message(2)->integer(3)); m.remove(4); m.remove(5);
    const QString path = files::standard(u.toLocalFile());
    for (const int n : {3, 4}) {
        const QString folder = root(n) + u'/';
        if (path.startsWith(folder, Qt::CaseInsensitive)) { m.edit({4}, [&](WireMessage &r) { r.setInt(1, n); r.setString(2, path.mid(folder.size())); }); break; }
    }
}
static int replaceIn(WireMessage &m, const Target &target, int depth)
{
    if (const auto u = location(m)) {
        const auto now = target(described(m, *u));
        if (!now || *now == *u) return 0;
        set(*now, m);
        return 1;
    }
    int n = 0;
    if (depth > 60) return 0;
    for (auto &f : m.fields) {
        if (f.value.type != WireMessage::Value::Bytes || !mayHold(f.value.bytes)) continue;
        auto c = WireMessage::parse(f.value.bytes);
        if (!c) continue;
        if (const int k = replaceIn(*c, target, depth + 1); k > 0) { f.value.bytes = c->encoded(); n += k; }
    }
    return n;
}
int replace(WireMessage &m, const Target &target) { return replaceIn(m, target, 0); }
int replace(ProPresentation &p, const Target &target)
{
    int n = 0;
    for (auto &c : p.cues) n += replace(c.raw, target);
    for (auto &f : p.raw.fields) {
        if (isApart(f.number)) continue;
        WireMessage one;
        one.fields = {f};
        if (const int k = replace(one, target); k > 0) { f = one.fields[0]; n += k; }
    }
    return n;
}

QString key(const QString &path) { return QDir::cleanPath(QDir::fromNativeSeparators(path)).normalized(QString::NormalizationForm_C).toCaseFolded(); }
QString resolve(const QUrl &u, const QString &mediaFolder)
{
    if (!u.isLocalFile()) return {};
    if (const QString p = u.toLocalFile(); QFileInfo::exists(p)) return files::standard(p);
    const QString local = mediaFolder + u'/' + u.fileName();
    return !u.fileName().isEmpty() && QFileInfo(local).isFile() ? local : QString();
}
QString root(int number)
{
    using S = QStandardPaths;
    static const QHash<int, S::StandardLocation> places{{2, S::HomeLocation}, {3, S::DocumentsLocation}, {4, S::DownloadLocation}, {5, S::MusicLocation}, {6, S::PicturesLocation}, {7, S::MoviesLocation}, {11, S::DesktopLocation}};
    const auto i = places.constFind(number);
    return i == places.constEnd() ? QString() : files::standard(S::writableLocation(*i));
}
QString atHome(const MediaReference &r)
{
    if (!r.below.isEmpty() && !r.below.contains(u"..")) if (const QString f = root(r.root); !f.isEmpty()) return f + u'/' + QDir::fromNativeSeparators(r.below);
    // “/Users/name/…” of a Mac, “C:/Users/name/…” of Windows.
    static const QRegularExpression home(u"^(?:[A-Za-z]:)?/Users/([^/]+)/(?:OneDrive[^/]*/)?([^/]+)/(.+)$"_s, QRegularExpression::CaseInsensitiveOption);
    const auto m = home.match(QDir::fromNativeSeparators(r.path()));
    if (!m.hasMatch()) return {};
    static const QHash<QString, int> folders{{u"documents"_s, 3}, {u"downloads"_s, 4}, {u"music"_s, 5}, {u"pictures"_s, 6}, {u"movies"_s, 7}, {u"videos"_s, 7}, {u"desktop"_s, 11}};
    const int n = folders.value(m.captured(2).toLower());
    return n ? root(n) + u'/' + m.captured(3) : root(2) + u'/' + m.captured(2) + u'/' + m.captured(3);
}

std::optional<MediaReference> reference(const WireMessage &m) { const auto u = location(m); return u ? std::optional(described(m, *u)) : std::nullopt; }
QString here(const MediaReference &r)
{
    const QString own = r.path();
    if (own.isEmpty() || QFileInfo::exists(own)) return own.isEmpty() ? own : files::standard(own);
    const QString home = atHome(r);
    return !home.isEmpty() && QFileInfo::exists(home) ? home : own;
}

} // namespace medialink

// MARK: Files

std::optional<ProSize> mediafacts::pictureSize(const QString &path)
{
    QImageReader r(path);
    r.setDecideFormatFromContent(true);
    QSize s = r.size();
    if (s.isValid() && !s.isEmpty()) { if (r.transformation() & QImageIOHandler::TransformationRotate90) s.transpose(); return ProSize{double(s.width()), double(s.height())}; }
    // What Qt does not know, the system may: photos of phones.
    if (mediaKind(QFileInfo(path).suffix()) != MediaKind::Image) return std::nullopt;
    const QImage i = systemPicture(path, 1 << 15);
    return i.isNull() ? std::nullopt : std::optional(ProSize{double(i.width()), double(i.height())});
}

namespace {
/// The boxes of an MP4 or MOV file. Nothing in it is trusted: sizes stay inside their parent.
struct Boxes {
    QFile file;
    double seconds = 0;
    ProSize pixels{0, 0};
    int steps = 0;
    QByteArray at(qint64 pos, qint64 n) { return file.seek(pos) ? file.read(n) : QByteArray(); }
    static quint32 u32(const QByteArray &d, qsizetype i) { return i + 4 <= d.size() ? qFromBigEndian<quint32>(d.constData() + i) : 0; }
    static quint64 u64(const QByteArray &d, qsizetype i) { return i + 8 <= d.size() ? qFromBigEndian<quint64>(d.constData() + i) : 0; }
    void walk(qint64 from, qint64 to, int depth)
    {
        while (from + 8 <= to && ++steps < 20000) {
            const auto head = at(from, 16);
            if (head.size() < 8) return;
            qint64 size = u32(head, 0), skip = 8;
            if (size == 1) { size = qint64(u64(head, 8)); skip = 16; } else if (size == 0) size = to - from;
            if (size < skip || size > to - from) return;
            const auto type = head.mid(4, 4);
            if (depth < 4 && (type == "moov" || type == "trak")) walk(from + skip, from + size, depth + 1);
            else if (type == "mvhd") {
                const auto d = at(from + skip, 32);
                const bool isLong = !d.isEmpty() && d[0] == 1;
                const double scale = u32(d, isLong ? 20 : 12), length = isLong ? double(u64(d, 24)) : double(u32(d, 16));
                if (scale > 0) seconds = length / scale;
            } else if (type == "tkhd") {
                const auto d = at(from + skip, 96);
                const qsizetype o = !d.isEmpty() && d[0] == 1 ? 88 : 76;
                const double w = u32(d, o) / 65536.0, h = u32(d, o + 4) / 65536.0;
                if (w * h > pixels.width * pixels.height) pixels = {w, h};
            }
            from += size;
        }
    }
};
}
std::optional<mediafacts::Film> mediafacts::film(const QString &path)
{
    Boxes b;
    b.file.setFileName(path);
    if (!b.file.open(QIODevice::ReadOnly)) return std::nullopt;
    const auto head = b.at(0, 12);
    if (head.size() < 12) return std::nullopt;
    if (head.startsWith("RIFF") && head.endsWith("WAVE")) {
        qint64 at = 12; double rate = 0;
        for (int n = 0; n < 200 && at + 8 <= b.file.size(); ++n) {
            const auto d = b.at(at, 24);
            if (d.size() < 8) break;
            const qint64 size = qFromLittleEndian<quint32>(d.constData() + 4);
            if (d.startsWith("fmt ") && d.size() >= 20) rate = qFromLittleEndian<quint32>(d.constData() + 16);
            if (d.startsWith("data")) return rate > 0 ? std::optional(Film{double(qMin(size, b.file.size() - at - 8)) / rate, {0, 0}}) : std::nullopt;
            at += 8 + size + (size & 1);
        }
        return std::nullopt;
    }
    if (head.startsWith("FORM")) {
        qint64 at = 12;
        for (int n = 0; n < 200 && at + 8 <= b.file.size(); ++n) {
            const auto d = b.at(at, 26);
            if (d.size() < 8) break;
            const qint64 size = Boxes::u32(d, 4);
            if (d.startsWith("COMM") && d.size() >= 26) {
                // The rate is a number of 80 bits.
                const int exponent = (uchar(d[16]) & 0x7f) << 8 | uchar(d[17]);
                const double rate = std::ldexp(double(Boxes::u64(d, 18)), exponent - 16383 - 63);
                return rate > 0 && std::isfinite(rate) ? std::optional(Film{Boxes::u32(d, 10) / rate, {0, 0}}) : std::nullopt;
            }
            at += 8 + size + (size & 1);
        }
        return std::nullopt;
    }
    b.walk(0, b.file.size(), 0);
    return b.seconds > 0 || b.pixels.width > 0 ? std::optional(Film{b.seconds, b.pixels}) : std::nullopt;
}

// MARK: Searching

void MediaSearch::add(const QString &folder, const StopSign &sign)
{
    filesBelow(folder, [&](const QFileInfo &f) {
        if (mediaKind(f.suffix()) != MediaKind::Other) {
            ++count;
            names[key(f.fileName())].append(f.filePath());
            stems[key(f.completeBaseName())].append(f.filePath());
        }
        return !sign.isOn();
    });
}
QList<MediaSearch::Match> MediaSearch::matches(const MediaReference &r) const
{
    const QString name = r.name();
    QStringList same = names.value(key(name));
    const QString home = medialink::atHome(r);
    if (!home.isEmpty() && QFileInfo(home).isFile() && !same.contains(home, Qt::CaseInsensitive)) same.prepend(home);
    QStringList similar;
    for (const auto &p : stems.value(key(QFileInfo(name).completeBaseName()))) if (!same.contains(p) && mediaKind(QFileInfo(p).suffix()) == r.kind) similar.append(p);
    QList<Match> out;
    auto take = [&](const QStringList &l, Quality q) {
        for (const auto &p : l.mid(0, 40)) {
            const qint64 bytes = QFileInfo(p).size();
            if (bytes > 0) out.append({p, q == Quality::SameName && agrees(p, r) ? Quality::Confirmed : q, bytes});
        }
    };
    take(same, Quality::SameName);
    take(similar, Quality::SimilarName);
    std::stable_sort(out.begin(), out.end(), [&](const Match &a, const Match &b) {
        if (a.quality != b.quality) return a.quality > b.quality;
        if ((a.path == home) != (b.path == home)) return a.path == home;
        return a.bytes != b.bytes ? a.bytes > b.bytes : a.path < b.path;
    });
    return out;
}
bool MediaSearch::agrees(const QString &path, const MediaReference &r)
{
    auto near1 = [](double a, double b) { return std::abs(a - b) < 1; };
    if (r.kind == MediaKind::Image) {
        const auto has = r.pixels ? mediafacts::pictureSize(path) : std::nullopt;
        return has && ((near1(has->width, r.pixels->width) && near1(has->height, r.pixels->height)) || (near1(has->width, r.pixels->height) && near1(has->height, r.pixels->width)));
    }
    if (r.kind == MediaKind::Other || !(r.pixels || r.duration.value_or(0) > 0)) return false;
    const auto f = mediafacts::film(path);
    if (!f) return false;
    if (r.duration.value_or(0) > 0) return std::abs(f->seconds - *r.duration) < 0.5;
    return near1(f->pixels.width, r.pixels->width) && near1(f->pixels.height, r.pixels->height);
}

} // namespace amvon
