#pragma once
#include "Http.h"

namespace amvon::websocket {

// RFC 6455 framing for the server side: masked frames in, unmasked frames out.

struct Message {
    enum class Kind { Text, Ping, Pong, Close };
    Kind kind = Kind::Text;
    QByteArray data; ///< the words, valid UTF-8, or what a ping carries
    bool operator==(const Message &) const = default;
};
struct ProtocolError { quint16 code = 1002; };

QByteArray accept(const QByteArray &key);
/// The answer that opens the socket. Throws `HttpError`.
HttpResponse handshake(const HttpRequest &r);
QByteArray frame(quint8 opcode, const QByteArray &payload);
inline QByteArray text(const QByteArray &words) { return frame(1, words); }
QByteArray close(quint16 code);

class Reader {
public:
    static constexpr qsizetype maxMessage = 64 << 10;
    void append(const QByteArray &d) { buffer.append(d); }
    /// Throws `ProtocolError`.
    std::optional<Message> next();
private:
    QByteArray buffer;
    std::optional<QByteArray> partial;
};

} // namespace amvon::websocket
