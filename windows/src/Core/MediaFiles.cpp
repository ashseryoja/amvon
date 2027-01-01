#include "MediaFiles.h"
#include "Workspace.h"
#include <QFileInfo>
#include <QMimeDatabase>

using namespace Qt::StringLiterals;

namespace amvon::mediafiles {

using Kind = MediaItem::Kind;
static const QStringList &list(Kind k)
{
    static const QStringList pictures{u"png"_s, u"jpg"_s, u"jpeg"_s, u"jpe"_s, u"jfif"_s, u"webp"_s, u"gif"_s, u"bmp"_s, u"tif"_s, u"tiff"_s, u"svg"_s, u"heic"_s, u"heif"_s, u"avif"_s, u"ico"_s};
    static const QStringList films{u"mp4"_s, u"m4v"_s, u"mov"_s, u"avi"_s, u"mkv"_s, u"webm"_s, u"wmv"_s, u"mpg"_s, u"mpeg"_s, u"m2ts"_s, u"mts"_s, u"ts"_s, u"mxf"_s, u"flv"_s, u"3gp"_s, u"ogv"_s, u"asf"_s, u"vob"_s};
    static const QStringList sounds{u"mp3"_s, u"m4a"_s, u"wav"_s, u"aac"_s, u"aif"_s, u"aiff"_s, u"aifc"_s, u"flac"_s, u"wma"_s, u"ogg"_s, u"oga"_s, u"opus"_s, u"caf"_s, u"mka"_s, u"ac3"_s, u"mp2"_s};
    static const QStringList none;
    return k == Kind::Image ? pictures : k == Kind::Video ? films : k == Kind::Audio ? sounds : none;
}
std::optional<Kind> kind(const QString &path)
{
    const QString end = QFileInfo(path).suffix().toLower();
    for (const auto k : {Kind::Image, Kind::Video, Kind::Audio}) if (list(k).contains(end)) return k;
    if (end.isEmpty() || end == u"pro") return std::nullopt;
    const QString type = QMimeDatabase().mimeTypeForFile(path, QMimeDatabase::MatchExtension).name();
    if (type.startsWith(u"image/")) return Kind::Image;
    if (type.startsWith(u"video/")) return Kind::Video;
    if (type.startsWith(u"audio/")) return Kind::Audio;
    return std::nullopt;
}
double start(const ProMedia &m)
{
    const auto t = m.content() == ProMedia::Content::Video ? m.raw.at({6, 3}) : std::nullopt;
    return t ? std::max(0.0, t->real(2).value_or(0)) : 0;
}
std::optional<MediaItem> item(const QString &path)
{
    const auto k = kind(path);
    if (!k) return std::nullopt;
    MediaItem m(QFileInfo(path).completeBaseName(), files::standard(path), *k);
    if (*k == Kind::Audio) m.playback = PlaybackMode::Stop;
    return m;
}
QStringList endings(const Kinds &kinds) { QStringList l; for (const auto k : kinds) l += list(k); return l; }
QString names(const Kinds &kinds)
{
    QStringList l;
    for (const auto k : kinds) l << (k == Kind::Image ? u"pictures"_s : k == Kind::Video ? u"videos"_s : u"sounds"_s);
    QString s = l.size() < 2 ? l.value(0) : l.mid(0, l.size() - 1).join(u", "_s) + u" and "_s + l.last();
    if (!s.isEmpty()) s[0] = s[0].toUpper();
    return s;
}
desktop::Choice choice(const QString &title, const QString &button, const Kinds &kinds, bool many) { desktop::Choice c; c.title = title; c.button = button; c.endings = endings(kinds); c.kinds = names(kinds); c.many = many; return c; }

} // namespace amvon::mediafiles
