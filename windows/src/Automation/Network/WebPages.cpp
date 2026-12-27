#include "WebPages.h"
#include <QFile>

namespace amvon::webpages {

namespace {
QByteArray read(const char *name)
{
    QFile f(QStringLiteral(":/amvon/") + QString::fromLatin1(name));
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
QByteArray page(const char *title, const char *script) { return read("automation/web/page.html").replace("%TITLE%", title).replace("%SCRIPT%", script); }
}

std::optional<HttpResponse> file(const QString &path)
{
    if (path == QStringLiteral("/") || path == QStringLiteral("/remote")) return HttpResponse::content(page("Amvon remote", "/remote.js"), "text/html");
    if (path == QStringLiteral("/stage")) return HttpResponse::content(page("Amvon stage", "/stage.js"), "text/html");
    if (path == QStringLiteral("/remote.js")) return HttpResponse::content(read("automation/web/shared.js") + read("automation/web/remote.js"), "text/javascript");
    if (path == QStringLiteral("/stage.js")) return HttpResponse::content(read("automation/web/shared.js") + read("automation/web/stage.js"), "text/javascript");
    if (path == QStringLiteral("/style.css")) return HttpResponse::content(read("automation/web/style.css"), "text/css");
    if (path == QStringLiteral("/icon.svg") || path == QStringLiteral("/favicon.ico")) return HttpResponse::content(read("automation/web/icon.svg"), "image/svg+xml");
    if (path == QStringLiteral("/unbounded.ttf")) {
        // Headings use the font the program itself carries (SIL Open Font License); without it the phone's own font is used.
        HttpResponse r;
        r.body = read("fonts/Unbounded.ttf");
        if (r.body.isEmpty()) return std::nullopt;
        r.with("Content-Type", "font/ttf").with("Cache-Control", "private, max-age=604800");
        return r;
    }
    return std::nullopt;
}

} // namespace amvon::webpages
