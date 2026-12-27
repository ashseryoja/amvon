#include "MidiMessage.h"
#include <algorithm>

namespace amvon {

namespace {
int at(const QByteArray &b, qsizetype i) { return i < b.size() ? quint8(b[i]) : 0; }
/// How long a message is that begins with this byte; 0 for one that ends with F7, -1 for what cannot begin a message.
int lengthOf(int s)
{
    if (s == 0xf0) return 0;
    if ((s >= 0xc0 && s <= 0xdf) || s == 0xf1 || s == 0xf3) return 2;
    if ((s >= 0x80 && s <= 0xbf) || (s >= 0xe0 && s <= 0xef) || s == 0xf2) return 3;
    return s == 0xf6 || s == 0xf8 || s == 0xfa || s == 0xfb || s == 0xfc || s == 0xfe || s == 0xff ? 1 : -1;
}
}

std::optional<MidiMessage> MidiMessage::from(const QByteArray &b)
{
    if (b.isEmpty() || at(b, 0) < 0x80) return std::nullopt;
    const int s = at(b, 0);
    MidiMessage m;
    m.bytes = b;
    m.channel = (s & 15) + 1;
    m.number = at(b, 1) & 127;
    m.value = at(b, 2) & 127;
    const auto n = b.size();
    if (s >> 4 == 8 && n == 3) m.kind = Kind::NoteOff;
    else if (s >> 4 == 9 && n == 3) m.kind = m.value == 0 ? Kind::NoteOff : Kind::Note; // many keyboards send note on with no velocity for release
    else if (s >> 4 == 11 && n == 3) m.kind = Kind::Control;
    else if (s >> 4 == 12 && n == 2) { m.kind = Kind::Program; m.value = 127; }
    else if (s >= 0xf0) m.channel = 0;
    return m;
}
QString MidiMessage::noteName(int n)
{
    static const QStringList names{QStringLiteral("C"), QStringLiteral("C♯"), QStringLiteral("D"), QStringLiteral("D♯"), QStringLiteral("E"), QStringLiteral("F"), QStringLiteral("F♯"), QStringLiteral("G"), QStringLiteral("G♯"), QStringLiteral("A"), QStringLiteral("A♯"), QStringLiteral("B")};
    return names[n % 12] + QString::number(n / 12 - 1);
}
QString MidiMessage::title() const
{
    switch (kind) {
    case Kind::Note: return QStringLiteral("note %1 (%2), velocity %3, channel %4").arg(noteName(number)).arg(number).arg(value).arg(channel);
    case Kind::NoteOff: return QStringLiteral("release note %1 (%2), channel %3").arg(noteName(number)).arg(number).arg(channel);
    case Kind::Control: return QStringLiteral("control %1 to %2, channel %3").arg(number).arg(value).arg(channel);
    case Kind::Program: return QStringLiteral("program %1, channel %2").arg(number + 1).arg(channel);
    case Kind::Other: break;
    }
    return QString::fromLatin1(bytes.toHex(' ').toUpper());
}
QByteArray MidiMessage::make(Kind k, int channel, int number, int value)
{
    const int c = qBound(0, channel - 1, 15);
    const char n = char(qBound(0, number, 127)), v = char(qBound(0, value, 127));
    switch (k) {
    case Kind::Note: return {QByteArray(1, char(0x90 | c)) + n + v};
    case Kind::NoteOff: return {QByteArray(1, char(0x80 | c)) + n + '\0'};
    case Kind::Control: return {QByteArray(1, char(0xb0 | c)) + n + v};
    case Kind::Program: return {QByteArray(1, char(0xc0 | c)) + n};
    case Kind::Other: break;
    }
    return {};
}
std::optional<QList<QByteArray>> MidiMessage::split(const QByteArray &b)
{
    QList<QByteArray> out;
    const auto plain = [&](qsizetype from, qsizetype to) { for (auto i = from; i < to; ++i) if (at(b, i) >= 0x80) return false; return true; };
    for (qsizetype i = 0; i < b.size();) {
        const int n = at(b, i) < 0x80 ? -1 : lengthOf(at(b, i));
        if (n < 0) return std::nullopt;
        const auto end = n > 0 ? i + n : b.indexOf('\xf7', i) + 1;
        if (end <= i || end > b.size() || !plain(i + 1, n > 0 ? end : end - 1)) return std::nullopt;
        out.append(b.mid(i, end - i));
        i = end;
    }
    return out.isEmpty() ? std::nullopt : std::optional(out);
}
QByteArray MidiMessage::bytesOf(const QList<int> &values)
{
    QByteArray b;
    for (const int v : values) b.append(char(v & 255));
    return b;
}
QList<int> MidiMessage::valuesOf(const QByteArray &bytes)
{
    QList<int> l;
    for (const char c : bytes) l.append(quint8(c));
    return l;
}

QList<MidiMessage> MidiStream::read(const QByteArray &bytes)
{
    QList<MidiMessage> out;
    const auto give = [&](const QByteArray &b) { if (const auto m = MidiMessage::from(b)) out.append(*m); };
    for (const char c : bytes) {
        const int b = quint8(c);
        if (b >= 0xf8) { if (lengthOf(b) == 1) give(QByteArray(1, c)); continue; } // may come between any two bytes and changes nothing
        if (isLong) {
            if (b < 0x80 || b == 0xf7) {
                if (sysex.size() < 4096) sysex.append(c);
                if (b == 0xf7) { if (sysex.size() <= 4096 && sysex.endsWith('\xf7')) give(sysex); isLong = false; sysex.clear(); }
                continue;
            }
            isLong = false; // another message begins before the end: this one is lost
            sysex.clear();
        }
        if (b == 0xf0) { isLong = true; sysex = QByteArray(1, c); current.clear(); wanted = 0; continue; }
        if (b >= 0x80) {
            wanted = lengthOf(b);
            current = wanted > 0 ? QByteArray(1, c) : QByteArray();
            if (wanted == 1) { give(current); current.clear(); wanted = 0; }
            continue;
        }
        if (current.isEmpty()) continue; // the rest of something whose beginning was missed
        current.append(c);
        if (current.size() < wanted) continue;
        give(current);
        // Running status: the next message of the same kind may leave its first byte out.
        if (quint8(current[0]) < 0xf0) current.truncate(1); else { current.clear(); wanted = 0; }
    }
    return out;
}

} // namespace amvon
