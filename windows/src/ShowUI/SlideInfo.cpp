#include "SlideInfo.h"
#include "Render/ElementStyle.h"
#include <QFileInfo>
#include <QImageReader>
#include <QMimeDatabase>
#include <QSet>

namespace amvon {

SlideInfo::SlideInfo(const ProCue &c, bool f) : cue(c), key(c.id().toUpper()), isEnabled(c.isEnabled()), fits(f)
{
    const auto list = cue.actions();
    for (const auto &a : list) if ((slide = a.slide())) break;
    hash = slide ? qHash(slide->raw.encoded()) : 0;
    if (const auto l = cue.label(); l && !l->text.isEmpty()) label = l;
    if (const auto k = cue.hotKey()) hotKey = ProKey::name(*k).value_or(QString());
    advance = cue.advance();
    if (slide && actions::setsTransition(slide->raw.message(5))) transition = amvon::transition(*slide);
    if (slide) for (const auto &e : slide->elements()) { if (linkedTimer(e)) hasTimer = true; if (e.fillEnabled()) if (const auto m = e.fillMedia()) media.append(*m); }
    int place = 0;
    for (const auto &a : list) {
        if (const auto m = a.media()) {
            media.insert(place++, *m);
            if (!backdrop && a.isEnabled() && (m->content() == ProMedia::Content::Image || m->content() == ProMedia::Content::Video)) backdrop = m;
        }
        if (a.is(ProAction::Slide) || a.is(ProAction::SlideDestination)) continue;
        const auto [symbol, title] = face(a);
        badges.append({a.id(), symbol, title, a.isEnabled(), a.typeCode()});
    }
    if (backdrop) hash = qHashMulti(hash, backdrop->raw.encoded());
}
std::pair<QString, QString> SlideInfo::face(const ProAction &a)
{
    const auto r = a.reference();
    const QString name = r ? r->name : a.name();
    auto t = [&](const char *kind) { return name.isEmpty() ? QString::fromLatin1(kind) : QString::fromLatin1(kind) + QStringLiteral(": ") + name; };
    auto s = [](const char *symbol) { return QString::fromLatin1(symbol); };
    switch (a.typeCode()) {
    case ProAction::Media: {
        const auto m = a.media();
        const auto u = m ? m->url() : std::nullopt;
        const QString file = u ? QFileInfo(u->path()).completeBaseName() : QString();
        switch (m ? m->content() : ProMedia::Content::Unknown) {
        case ProMedia::Content::Audio: return {s("speaker.wave.2"), QStringLiteral("Audio: ") + file};
        case ProMedia::Content::Video: return {s("film"), QStringLiteral("Video: ") + file};
        case ProMedia::Content::Image: return {s("photo"), QStringLiteral("Picture: ") + file};
        default: return {s("photo.on.rectangle"), QStringLiteral("Media: ") + file};
        }
    }
    case ProAction::Macro: return {s("square.stack.3d.up"), t("Macro")};
    case ProAction::Look: return {s("rectangle.3.group"), t("Look")};
    case ProAction::Timer: return {s("timer"), t("Timer")};
    case ProAction::Prop: return {s("seal"), t("Prop")};
    case ProAction::Message: return {s("text.bubble"), t("Message")};
    case ProAction::Mask: return {s("theatermasks"), t("Mask")};
    case ProAction::Clear: return {s("xmark.circle"), a.name().isEmpty() ? QStringLiteral("Clear") : a.name()};
    case ProAction::ClearGroup: return {s("xmark.circle"), t("Clear group")};
    case ProAction::Stage: { QStringList l; for (const auto &x : a.stageAssignments()) l.append(x.layoutName); return {s("person.wave.2"), QStringLiteral("Stage: ") + l.join(QStringLiteral(", "))}; }
    case ProAction::Communication: return {s("antenna.radiowaves.left.and.right"), t("Device command")};
    case ProAction::AudioInput: return {s("mic"), t("Audio input")};
    default: return {s("bolt"), name.isEmpty() ? QStringLiteral("Action %1").arg(a.typeCode()) : name};
    }
}

namespace slidework {

static ProSlide dressed(const SlideInfo &i, const ProSlide &s, const std::optional<ThemeLook> &t)
{
    if (i.fits && t && t->isScripture) return theming::scripture(t->slide, s);
    const auto theme = t ? std::optional(t->slide) : std::nullopt;
    return i.fits ? theming::fit(theme, s) : theming::apply(theme, s);
}
bool needsPicture(const SlideInfo &i, const std::optional<ThemeLook> &t, bool backdrop) { return i.slide && (t || i.fits || (backdrop && i.backdrop && !i.slide->drawsBackground())); }

SlideFacts facts(const SlideInfo &i, const std::optional<ThemeLook> &theme, bool backdrop, const Finder &find)
{
    SlideFacts f;
    for (const auto &m : i.media) if (!find(m)) { const auto u = m.url(); f.missing.append(u ? QFileInfo(u->path()).fileName() : QStringLiteral("?")); }
    if (!i.slide) return f;
    ProSlide shown = theme || i.fits ? dressed(i, *i.slide, theme) : *i.slide;
    const auto canvas = shown.size();
    for (const auto &e : shown.elements()) {
        // A box that lies outside the picture is hidden on purpose; only visible text can be cut off.
        const auto r = e.frame();
        if (r.x < canvas.width && r.y < canvas.height && r.x + r.width > 0 && r.y + r.height > 0 && !e.isHidden() && TextLayout::overflows(e)) { f.overflows = true; break; }
    }
    QStringList words;
    // A text that counts along with a timer is stored empty: the name of the timer tells what it is.
    for (const auto &e : i.slide->elements()) {
        if (e.isHidden()) continue;
        QString s = RichText::plain(e).trimmed();
        if (s.isEmpty()) s = linkedTimer(e).value_or(s);
        if (!s.isEmpty()) words.append(s);
    }
    f.text = words.join(u'\n');
    if (!needsPicture(i, theme, backdrop)) return f;
    if (backdrop && i.backdrop && !shown.drawsBackground())
        if (const auto file = find(*i.backdrop)) {
            ProMedia m = *i.backdrop;
            m.setUrl(QUrl::fromLocalFile(*file));
            setScaling(m, PictureScaling::Fill);
            ProElement e(QString(), {0, 0, canvas.width, canvas.height});
            e.setFillEnabled(true);
            fillWith(e, m);
            auto all = shown.elements();
            all.prepend(e);
            shown.setElements(all);
        }
    f.picture = shown;
    return f;
}
} // namespace slidework

namespace mediafiles {

static const QStringList pictures{QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("jpe"), QStringLiteral("jfif"), QStringLiteral("webp"), QStringLiteral("gif"), QStringLiteral("bmp"), QStringLiteral("tif"), QStringLiteral("tiff"), QStringLiteral("svg"), QStringLiteral("heic"), QStringLiteral("heif"), QStringLiteral("avif"), QStringLiteral("ico")};
static const QStringList films{QStringLiteral("mp4"), QStringLiteral("m4v"), QStringLiteral("mov"), QStringLiteral("avi"), QStringLiteral("mkv"), QStringLiteral("webm"), QStringLiteral("wmv"), QStringLiteral("mpg"), QStringLiteral("mpeg"), QStringLiteral("m2ts"), QStringLiteral("mts"), QStringLiteral("ts"), QStringLiteral("3gp"), QStringLiteral("flv"), QStringLiteral("ogv")};
static const QStringList sounds{QStringLiteral("mp3"), QStringLiteral("m4a"), QStringLiteral("wav"), QStringLiteral("aac"), QStringLiteral("aif"), QStringLiteral("aiff"), QStringLiteral("aifc"), QStringLiteral("flac"), QStringLiteral("wma"), QStringLiteral("ogg"), QStringLiteral("oga"), QStringLiteral("opus"), QStringLiteral("caf")};

std::optional<MediaItem::Kind> kind(const QString &path)
{
    const QString end = QFileInfo(path).suffix().toLower();
    if (pictures.contains(end)) return MediaItem::Kind::Image;
    if (films.contains(end)) return MediaItem::Kind::Video;
    if (sounds.contains(end)) return MediaItem::Kind::Audio;
    if (end.isEmpty() || end == u"pro") return std::nullopt;
    const QString type = QMimeDatabase().mimeTypeForFile(path, QMimeDatabase::MatchExtension).name();
    if (type.startsWith(u"image/")) return MediaItem::Kind::Image;
    if (type.startsWith(u"video/")) return MediaItem::Kind::Video;
    if (type.startsWith(u"audio/")) return MediaItem::Kind::Audio;
    return std::nullopt;
}
std::optional<MediaItem> item(const QString &path)
{
    const auto k = kind(path);
    if (!k) return std::nullopt;
    MediaItem m(QFileInfo(path).completeBaseName(), files::standard(path), *k);
    if (*k == MediaItem::Kind::Audio) m.playback = PlaybackMode::Stop;
    return m;
}
std::optional<ProSize> size(const MediaItem &m)
{
    if (m.kind == MediaItem::Kind::Image) {
        QImageReader r(m.path);
        r.setAutoTransform(true);
        QSize s = r.size();
        if (r.transformation() & QImageIOHandler::TransformationRotate90) s.transpose();
        return s.isEmpty() ? std::nullopt : std::optional(ProSize{double(s.width()), double(s.height())});
    }
    if (m.kind == MediaItem::Kind::Video && ImageCache::shared().videoFrame) {
        const QSize s = ImageCache::shared().videoFrame(m.path).size();
        return s.isEmpty() ? std::nullopt : std::optional(ProSize{double(s.width()), double(s.height())});
    }
    return std::nullopt;
}
QStringList filters()
{
    QStringList all;
    for (const auto &l : {pictures, films, sounds}) for (const auto &e : l) all.append(QStringLiteral("*.") + e);
    return {QStringLiteral("Pictures, videos and sounds (") + all.join(u' ') + u')', QStringLiteral("All files (*)")};
}

} // namespace mediafiles
} // namespace amvon
