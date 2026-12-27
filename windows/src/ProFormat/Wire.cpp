#include "Wire.h"
#include <bit>
#include <cstring>

namespace amvon {

WireMessage::Value WireMessage::Value::fixed64(double v) { return {Fixed64, std::bit_cast<quint64>(v), {}}; }
WireMessage::Value WireMessage::Value::fixed32(float v) { return {Fixed32, std::bit_cast<quint32>(v), {}}; }

std::optional<WireMessage> WireMessage::parse(const QByteArray &data, QString *error)
{
    const auto *b = reinterpret_cast<const uchar *>(data.constData());
    const qsizetype count = data.size();
    qsizetype i = 0;
    const char *problem = nullptr;
    auto varint = [&]() -> quint64 {
        quint64 result = 0;
        int shift = 0;
        while (true) {
            if (i >= count) { problem = "truncated"; return 0; }
            const uchar c = b[i++];
            result |= quint64(c & 0x7F) << shift;
            if (!(c & 0x80)) return result;
            shift += 7;
            if (shift > 63) { problem = "bad varint"; return 0; }
        }
    };
    auto little = [&](int n) -> quint64 {
        if (count - i < n) { problem = "truncated"; return 0; }
        quint64 v = 0;
        for (int k = 0; k < n; ++k) v |= quint64(b[i + k]) << (8 * k);
        i += n;
        return v;
    };
    WireMessage out;
    while (i < count && !problem) {
        const quint64 tag = varint();
        if (problem) break;
        if ((tag >> 3) == 0 || (tag >> 3) > 536870911) { problem = "bad field"; break; }
        Field f;
        f.number = int(tag >> 3);
        switch (tag & 7) {
        case 0: f.value = Value::varint(varint()); break;
        case 1: f.value = {Value::Fixed64, little(8), {}}; break;
        case 5: f.value = {Value::Fixed32, little(4), {}}; break;
        case 2: {
            const quint64 n = varint();
            if (problem) break;
            if (n > quint64(count - i)) { problem = "truncated"; break; }
            f.value = Value::data(data.mid(i, qsizetype(n)));
            i += qsizetype(n);
            break;
        }
        default: problem = "bad wire type";
        }
        if (!problem) out.fields.append(std::move(f));
    }
    if (problem) {
        if (error) *error = QString::fromLatin1(problem);
        return std::nullopt;
    }
    return out;
}

QByteArray WireMessage::encoded() const
{
    qsizetype room = 0;
    for (const auto &f : fields) room += 15 + f.value.bytes.size();
    QByteArray o;
    o.reserve(room);
    auto varint = [&](quint64 v) {
        while (v > 0x7F) { o.append(char(uchar(v & 0x7F) | 0x80)); v >>= 7; }
        o.append(char(v));
    };
    auto little = [&](quint64 v, int n) { for (int k = 0; k < n; ++k) o.append(char(uchar(v >> (8 * k)))); };
    for (const auto &f : fields) {
        const quint64 n = quint64(f.number) << 3;
        switch (f.value.type) {
        case Value::Varint: varint(n); varint(f.value.number); break;
        case Value::Fixed64: varint(n | 1); little(f.value.number, 8); break;
        case Value::Fixed32: varint(n | 5); little(f.value.number, 4); break;
        case Value::Bytes: varint(n | 2); varint(quint64(f.value.bytes.size())); o.append(f.value.bytes); break;
        }
    }
    return o;
}

const WireMessage::Value *WireMessage::last(int n) const
{
    for (auto i = fields.size() - 1; i >= 0; --i)
        if (fields[i].number == n) return &fields[i].value;
    return nullptr;
}
QList<WireMessage::Value> WireMessage::values(int n) const
{
    QList<Value> r;
    for (const auto &f : fields) if (f.number == n) r.append(f.value);
    return r;
}
bool WireMessage::has(int n) const { return last(n) != nullptr; }
std::optional<QByteArray> WireMessage::data(int n) const
{
    const auto *v = last(n);
    return v && v->type == Value::Bytes ? std::optional(v->bytes) : std::nullopt;
}
std::optional<QString> WireMessage::string(int n) const
{
    const auto *v = last(n);
    return v && v->type == Value::Bytes ? std::optional(QString::fromUtf8(v->bytes)) : std::nullopt;
}
std::optional<qint64> WireMessage::integer(int n) const
{
    const auto *v = last(n);
    return v && v->type == Value::Varint ? std::optional(qint64(v->number)) : std::nullopt;
}
std::optional<double> WireMessage::real(int n) const
{
    const auto *v = last(n);
    return v && v->type == Value::Fixed64 ? std::optional(std::bit_cast<double>(v->number)) : std::nullopt;
}
std::optional<float> WireMessage::single(int n) const
{
    const auto *v = last(n);
    return v && v->type == Value::Fixed32 ? std::optional(std::bit_cast<float>(quint32(v->number))) : std::nullopt;
}
std::optional<WireMessage> WireMessage::message(int n) const
{
    const auto *v = last(n);
    return v && v->type == Value::Bytes ? parse(v->bytes) : std::nullopt;
}
QList<WireMessage> WireMessage::messages(int n) const
{
    QList<WireMessage> r;
    for (const auto &f : fields)
        if (f.number == n && f.value.type == Value::Bytes)
            if (auto m = parse(f.value.bytes)) r.append(std::move(*m));
    return r;
}
std::optional<WireMessage> WireMessage::at(std::initializer_list<int> path) const
{
    std::optional<WireMessage> m = *this;
    for (int p : path) {
        if (!m) return std::nullopt;
        m = m->message(p);
    }
    return m;
}

void WireMessage::set(int n, std::optional<Value> value)
{
    if (!value) { fields.removeIf([n](const Field &f) { return f.number == n; }); return; }
    for (auto i = fields.size() - 1; i >= 0; --i)
        if (fields[i].number == n) { fields[i].value = std::move(*value); return; }
    qsizetype at = 0;
    while (at < fields.size() && fields[at].number <= n) ++at;
    fields.insert(at, Field{n, std::move(*value)});
}
void WireMessage::setData(int n, const std::optional<QByteArray> &v) { set(n, v ? std::optional(Value::data(*v)) : std::nullopt); }
void WireMessage::setString(int n, const std::optional<QString> &v) { set(n, v ? std::optional(Value::data(v->toUtf8())) : std::nullopt); }
void WireMessage::setInt(int n, std::optional<qint64> v) { set(n, v ? std::optional(Value::varint(quint64(*v))) : std::nullopt); }
void WireMessage::setBool(int n, bool v) { set(n, v ? std::optional(Value::varint(1)) : std::nullopt); }
void WireMessage::setReal(int n, std::optional<double> v) { set(n, v ? std::optional(Value::fixed64(*v)) : std::nullopt); }
void WireMessage::setSingle(int n, std::optional<float> v) { set(n, v ? std::optional(Value::fixed32(*v)) : std::nullopt); }
void WireMessage::setMessage(int n, const std::optional<WireMessage> &v) { set(n, v ? std::optional(Value::data(v->encoded())) : std::nullopt); }
void WireMessage::setMessages(int n, const QList<WireMessage> &v)
{
    qsizetype first = -1, after = fields.size();
    for (qsizetype i = 0; i < fields.size(); ++i) {
        if (fields[i].number == n) { first = i; break; }
        if (fields[i].number > n && after == fields.size()) after = i;
    }
    const qsizetype at = first >= 0 ? first : after;
    fields.removeIf([n](const Field &f) { return f.number == n; });
    QList<Field> added;
    added.reserve(v.size());
    for (const auto &m : v) added.append(Field{n, Value::data(m.encoded())});
    fields = fields.mid(0, at) + added + fields.mid(at);
}
void WireMessage::edit(std::initializer_list<int> path, const std::function<void(WireMessage &)> &change) { editAt(path.begin(), qsizetype(path.size()), change); }
void WireMessage::editAt(const int *path, qsizetype count, const std::function<void(WireMessage &)> &change)
{
    if (count == 0) { change(*this); return; }
    WireMessage child = message(*path).value_or(WireMessage());
    child.editAt(path + 1, count - 1, change);
    setMessage(*path, child);
}

} // namespace amvon
