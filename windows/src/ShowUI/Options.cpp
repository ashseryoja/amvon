#include "Options.h"
#include "Core/Words.h"
#include <QUrl>

namespace amvon {

QJsonValue ListSource::toJson() const
{
    if (kind == Kind::Library) return QJsonObject{{QStringLiteral("library"), QJsonObject{{QStringLiteral("_0"), QString::fromLatin1(QUrl::fromLocalFile(path).toEncoded())}}}};
    if (kind == Kind::Playlist) return QJsonObject{{QStringLiteral("playlist"), QJsonObject{{QStringLiteral("_0"), text(list)}}}};
    return {};
}
bool ListSource::fromJson(const QJsonValue &j)
{
    const auto o = j.toObject();
    if (const auto u = QUrl(o[QStringLiteral("library")][QStringLiteral("_0")].toString()); u.isLocalFile()) { *this = library(u.toLocalFile()); return true; }
    if (const auto id = QUuid::fromString(o[QStringLiteral("playlist")][QStringLiteral("_0")].toString()); !id.isNull()) { *this = playlist(id); return true; }
    return false;
}

template<class V, class S> static void each(V &&v, S &s)
{
    v("style", s.style); v("size", s.size); v("themedGrid", s.usesTheme); v("showsMedia", s.showsMedia); v("clickShows", s.clickShows); v("continuesPlaylist", s.continuesPlaylist);
    v("updatesLive", s.updatesLive); v("slideSize", s.slideSize); v("transition", s.transition); v("previewScreen", s.previewScreen); v("sourcesHeight", s.sourcesHeight);
    v("source", s.source); v("closedFolders", s.closedFolders);
}
QJsonValue ShowOptions::toJson() const { json::Writer w; each(w, *this); return w.o; }
bool ShowOptions::fromJson(const QJsonValue &j)
{
    if (!j.isObject()) return false;
    const auto o = j.toObject();
    *this = {};
    each([&](const char *key, auto &value) { auto v = value; const auto i = o.constFind(QLatin1String(key)); if (i != o.constEnd() && !i->isNull() && json::read(QJsonValue(*i), v)) value = v; }, *this);
    size = qBound(smallest, size, biggest);
    if (slideSize.width < 1 || slideSize.height < 1) slideSize = {};
    return true;
}
QString text(const Transition &t) { return t.kind == Transition::Kind::Cut ? title(t.kind) : title(t.kind) + QStringLiteral(", ") + numbers::text(t.duration) + QStringLiteral(" s"); }

} // namespace amvon
