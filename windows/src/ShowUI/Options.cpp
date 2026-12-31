#include "Options.h"
#include "Core/Words.h"

namespace amvon {

template<class V, class S> static void each(V &&v, S &s)
{
    v("style", s.style); v("size", s.size); v("themedGrid", s.usesTheme); v("showsMedia", s.showsMedia); v("clickShows", s.clickShows); v("continuesPlaylist", s.continuesPlaylist);
    v("updatesLive", s.updatesLive); v("slideSize", s.slideSize); v("transition", s.transition); v("previewScreen", s.previewScreen); v("sourcesHeight", s.sourcesHeight);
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
