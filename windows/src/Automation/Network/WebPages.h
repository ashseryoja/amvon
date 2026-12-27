#pragma once
#include "Http.h"

namespace amvon::webpages {

/// The web remote and the stage view, from resources/web. Everything is served from here: no outside fonts, scripts or pictures.
/// Pages carry no data themselves; they sign in and use the same API as any other client.
std::optional<HttpResponse> file(const QString &path);

} // namespace amvon::webpages
