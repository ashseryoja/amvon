#include "Frames.h"
#include <QCryptographicHash>

namespace amvon::websocket {

QByteArray accept(const QByteArray &key) { return QCryptographicHash::hash(key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11", QCryptographicHash::Sha1).toBase64(); }

HttpResponse handshake(const HttpRequest &r)
{
    const auto key = r.header("sec-websocket-key").value_or(QByteArray());
    const auto bytes = QByteArray::fromBase64Encoding(key, QByteArray::AbortOnBase64DecodingErrors);
    if (r.method != QStringLiteral("GET") || r.header("sec-websocket-version") != QByteArray("13") || !bytes || bytes.decoded.size() != 16) throw HttpError{400, QStringLiteral("Bad WebSocket request")};
    HttpResponse x;
    x.status = 101;
    x.headers = {{"Upgrade", "websocket"}, {"Connection", "Upgrade"}, {"Sec-WebSocket-Accept", accept(key)}};
    return x;
}
QByteArray frame(quint8 opcode, const QByteArray &payload)
{
    QByteArray d;
    d.append(char(0x80 | opcode));
    const auto n = quint64(payload.size());
    if (n < 126) d.append(char(n));
    else if (n < 65536) { d.append(char(126)); d.append(char(n >> 8)); d.append(char(n & 255)); }
    else { d.append(char(127)); for (int i = 0; i < 8; ++i) d.append(char((n >> (56 - i * 8)) & 255)); }
    return d + payload;
}
QByteArray close(quint16 code)
{
    QByteArray d;
    d.append(char(code >> 8));
    d.append(char(code & 255));
    return frame(8, d);
}

std::optional<Message> Reader::next()
{
    for (;;) {
        const auto b = [&](qsizetype i) { return quint8(buffer[i]); };
        if (buffer.size() < 2) return std::nullopt;
        const bool final = b(0) & 0x80;
        const int op = b(0) & 0x0f;
        if ((b(0) & 0x70) || !(b(1) & 0x80)) throw ProtocolError{1002}; // no extensions; clients must mask
        qsizetype length = b(1) & 0x7f, at = 2;
        if (length == 126) {
            if (buffer.size() < 4) return std::nullopt;
            length = b(2) << 8 | b(3);
            at = 4;
        } else if (length == 127) {
            if (buffer.size() < 10) return std::nullopt;
            quint64 n = 0;
            for (int i = 2; i < 10; ++i) n = n << 8 | b(i);
            if (n > quint64(maxMessage)) throw ProtocolError{1009};
            length = qsizetype(n);
            at = 10;
        }
        if (op >= 8 && (!final || length > 125)) throw ProtocolError{1002};
        if (length + (partial ? partial->size() : 0) > maxMessage) throw ProtocolError{1009};
        if (buffer.size() < at + 4 + length) return std::nullopt;
        QByteArray payload = buffer.mid(at + 4, length);
        for (qsizetype i = 0; i < length; ++i) payload[i] = char(quint8(payload[i]) ^ b(at + (i & 3)));
        buffer.remove(0, at + 4 + length);
        switch (op) {
        case 0: if (!partial) throw ProtocolError{1002}; partial->append(payload); break;
        case 1: if (partial) throw ProtocolError{1002}; partial = payload; break;
        case 2: throw ProtocolError{1003};
        case 8: return Message{Message::Kind::Close, {}};
        case 9: return Message{Message::Kind::Ping, payload};
        case 10: return Message{Message::Kind::Pong, {}};
        default: throw ProtocolError{1002};
        }
        if (!final || !partial) continue;
        QByteArray whole = *std::exchange(partial, std::nullopt);
        if (!whole.isValidUtf8()) throw ProtocolError{1007};
        return Message{Message::Kind::Text, whole};
    }
}

} // namespace amvon::websocket
