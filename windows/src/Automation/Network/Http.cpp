#include "Http.h"
#include <QJsonDocument>
#include <QStringDecoder>
#include <algorithm>
#include <utility>

namespace amvon {

namespace {

const char *reason(int status)
{
    switch (status) {
    case 101: return "Switching Protocols";
    case 200: return "OK";
    case 204: return "No Content";
    case 304: return "Not Modified";
    case 400: return "Bad Request";
    case 401: return "Unauthorized";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 408: return "Request Timeout";
    case 409: return "Conflict";
    case 413: return "Content Too Large";
    case 414: return "URI Too Long";
    case 415: return "Unsupported Media Type";
    case 421: return "Misdirected Request";
    case 429: return "Too Many Requests";
    case 431: return "Request Header Fields Too Large";
    case 501: return "Not Implemented";
    case 503: return "Service Unavailable";
    case 505: return "HTTP Version Not Supported";
    default: return "Status";
    }
}

HttpError bad(const char *message) { return {400, QString::fromLatin1(message)}; }

/// Percent signs decoded, or nothing when they are not followed by two digits or the result is not UTF-8.
std::optional<QString> decoded(const QByteArray &s)
{
    const auto hex = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
    QByteArray r;
    r.reserve(s.size());
    for (qsizetype i = 0; i < s.size(); ++i) {
        if (s[i] != '%') { r.append(s[i]); continue; }
        if (i + 2 >= s.size() || hex(s[i + 1]) < 0 || hex(s[i + 2]) < 0) return std::nullopt;
        r.append(char(hex(s[i + 1]) * 16 + hex(s[i + 2])));
        i += 2;
    }
    QStringDecoder d(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
    QString text = d(r);
    if (d.hasError()) return std::nullopt;
    return text;
}

} // namespace

// MARK: Request

std::optional<QByteArray> HttpRequest::header(const char *name) const
{
    const auto i = headers.constFind(QByteArray(name));
    return i == headers.constEnd() ? std::nullopt : std::optional(*i);
}
QStringList HttpRequest::segments() const
{
    QStringList r;
    for (const auto &s : path.split(u'/', Qt::SkipEmptyParts)) r.append(decoded(s.toUtf8()).value_or(s));
    return r;
}
QHash<QByteArray, QByteArray> HttpRequest::cookies() const
{
    QHash<QByteArray, QByteArray> r;
    for (const auto &p : header("cookie").value_or(QByteArray()).split(';')) {
        const auto at = p.indexOf('=');
        if (at < 0) continue;
        const auto name = p.left(at).trimmed();
        if (!r.contains(name)) r.insert(name, p.mid(at + 1).trimmed());
    }
    return r;
}
bool HttpRequest::keepsAlive() const { return !header("connection").value_or(QByteArray()).toLower().contains("close"); }
bool HttpRequest::wantsWebSocket() const
{
    return header("upgrade").value_or(QByteArray()).toLower() == "websocket" && header("connection").value_or(QByteArray()).toLower().contains("upgrade");
}

// MARK: Response

HttpResponse HttpResponse::json(const QJsonObject &o, int status)
{
    HttpResponse r;
    r.status = status;
    r.with("Content-Type", "application/json; charset=utf-8");
    r.body = QJsonDocument(o).toJson(QJsonDocument::Compact);
    return r;
}
HttpResponse HttpResponse::error(int status, const QString &message, bool closes)
{
    auto r = json({{QStringLiteral("error"), message}}, status);
    r.closes = closes;
    return r;
}
HttpResponse HttpResponse::content(const QByteArray &body, const char *type)
{
    HttpResponse r;
    r.with("Content-Type", QByteArray(type) + "; charset=utf-8");
    r.body = body;
    return r;
}
bool HttpResponse::has(const char *name) const
{
    return std::any_of(headers.begin(), headers.end(), [&](const auto &h) { return h.first == name; });
}
QByteArray HttpResponse::encoded(bool head) const
{
    QByteArray s = "HTTP/1.1 " + QByteArray::number(status) + ' ' + reason(status) + "\r\n";
    for (const auto &[k, v] : headers) s += k + ": " + v + "\r\n";
    if (status != 101 && status != 204 && status != 304) s += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
    if (status != 101) s += closes ? "Connection: close\r\n" : "Connection: keep-alive\r\n";
    s += "\r\n";
    return head ? s : s + body;
}

// MARK: Parser

std::optional<HttpRequest> HttpParser::next()
{
    const auto end = buffer.indexOf("\r\n\r\n");
    if (end < 0) {
        if (buffer.size() > maxHeader) throw HttpError{431, QStringLiteral("Request headers are too large")};
        return std::nullopt;
    }
    if (end > maxHeader) throw HttpError{431, QStringLiteral("Request headers are too large")};
    const auto head = buffer.left(end);
    if (!head.isValidUtf8()) throw bad("Headers are not valid text");

    QList<QByteArray> lines;
    for (qsizetype at = 0; at <= head.size();) {
        const auto to = head.indexOf("\r\n", at);
        lines.append(head.mid(at, to < 0 ? -1 : to - at));
        if (to < 0) break;
        at = to + 2;
    }
    if (head.contains('\0') || std::any_of(lines.begin(), lines.end(), [](const auto &l) { return l.contains('\n') || l.contains('\r'); })) throw bad("Bad line ending");
    const auto first = lines.takeFirst().split(' ');
    if (first.size() != 3 || first[0].isEmpty() || !std::all_of(first[0].begin(), first[0].end(), [](char c) { return c >= 'A' && c <= 'Z'; })) throw bad("Bad request line");
    if (first[2] != "HTTP/1.1" && first[2] != "HTTP/1.0") throw HttpError{505, QStringLiteral("Use HTTP/1.1")};
    const auto &target = first[1];
    if (target.size() > maxTarget) throw HttpError{414, QStringLiteral("Address is too long")};
    if (!target.startsWith('/') || target.startsWith("//") || !std::all_of(target.begin(), target.end(), [](char c) { return c > 0x20 && c < 0x7f; })) throw bad("Bad address");
    if (lines.size() > maxFields) throw HttpError{431, QStringLiteral("Too many headers")};

    HttpRequest r;
    for (const auto &l : std::as_const(lines)) {
        const auto colon = l.indexOf(':');
        if (colon < 0) throw bad("Bad header");
        const auto name = l.left(colon).toLower(), value = l.mid(colon + 1).trimmed();
        static const QByteArray allowed("abcdefghijklmnopqrstuvwxyz0123456789-_.!#$%&'*+^`|~");
        if (name.isEmpty() || !std::all_of(name.begin(), name.end(), [](char c) { return allowed.contains(c); })) throw bad("Bad header name");
        const auto old = r.headers.find(name);
        if (old == r.headers.end()) { r.headers.insert(name, value); continue; }
        static const QList<QByteArray> single{"host", "content-length", "origin", "authorization", "transfer-encoding", "cookie"};
        if (single.contains(name)) throw bad("Repeated header");
        *old += ", " + value;
    }
    if (r.headers.contains("transfer-encoding")) throw HttpError{501, QStringLiteral("Send Content-Length instead of chunks")};
    qsizetype length = 0;
    if (const auto s = r.header("content-length")) {
        if (s->isEmpty() || !std::all_of(s->begin(), s->end(), [](char c) { return c >= '0' && c <= '9'; })) throw bad("Bad Content-Length");
        bool ok = false;
        const auto n = s->toLongLong(&ok);
        if (!ok || n > maxBody) throw HttpError{413, QStringLiteral("Request is too large")};
        length = qsizetype(n);
    }
    if (buffer.size() - end - 4 < length) return std::nullopt;

    const auto question = target.indexOf('?');
    r.method = QString::fromLatin1(first[0]);
    r.path = QString::fromLatin1(question < 0 ? target : target.left(question));
    if (question >= 0) {
        int n = 0;
        for (const auto &p : target.mid(question + 1).split('&')) {
            if (p.isEmpty()) continue;
            if (++n > 32) break;
            const auto at = p.indexOf('=');
            const auto word = [](QByteArray w) { return decoded(w.replace('+', ' ')).value_or(QString()); };
            r.query.insert(word(at < 0 ? p : p.left(at)), at < 0 ? QString() : word(p.mid(at + 1)));
        }
    }
    r.body = buffer.mid(end + 4, length);
    buffer.remove(0, end + 4 + length);
    return r;
}

} // namespace amvon
