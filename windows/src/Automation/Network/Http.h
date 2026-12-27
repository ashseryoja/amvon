#pragma once
#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QStringList>
#include <optional>

namespace amvon {

struct HttpRequest {
    QString method, path;
    QHash<QString, QString> query;
    QHash<QByteArray, QByteArray> headers; ///< names in lower case
    QByteArray body;
    /// Nothing when the header was not sent.
    std::optional<QByteArray> header(const char *name) const;
    /// Path pieces, percent-decoded one by one so an encoded slash cannot add a level.
    QStringList segments() const;
    QHash<QByteArray, QByteArray> cookies() const;
    bool keepsAlive() const;
    bool wantsWebSocket() const;
};

struct HttpResponse {
    int status = 200;
    QList<std::pair<QByteArray, QByteArray>> headers;
    QByteArray body;
    bool closes = false;

    static HttpResponse json(const QJsonObject &o, int status = 200);
    static HttpResponse error(int status, const QString &message, bool closes = false);
    static HttpResponse content(const QByteArray &body, const char *type);
    HttpResponse &with(const char *name, const QByteArray &value) { headers.emplaceBack(QByteArray(name), value); return *this; }
    bool has(const char *name) const;
    /// `head`: without the body, as the answer to HEAD.
    QByteArray encoded(bool head = false) const;
};

struct HttpError {
    int status = 400;
    QString message;
    bool operator==(const HttpError &) const = default;
};

/// Reads HTTP/1.1 requests from a stream. Anything ambiguous is refused, because two readings of one request are how checks get bypassed.
class HttpParser {
public:
    static constexpr qsizetype maxHeader = 16 << 10, maxBody = 64 << 10, maxTarget = 2 << 10, maxFields = 64;
    bool isEmpty() const { return buffer.isEmpty(); }
    qsizetype waiting() const { return buffer.size(); }
    void append(const QByteArray &d) { buffer.append(d); }
    /// Bytes that came after the last request, for example the first WebSocket frames.
    QByteArray takeRest() { return std::exchange(buffer, {}); }
    /// The next request, or nothing while it is not complete. Throws `HttpError`.
    std::optional<HttpRequest> next();
private:
    QByteArray buffer;
};

} // namespace amvon
