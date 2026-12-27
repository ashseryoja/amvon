#pragma once
#include <QByteArray>
#include <QList>
#include <QString>
#include <functional>
#include <initializer_list>
#include <optional>

namespace amvon {

/// Lossless protobuf message. Fields keep their order and unknown fields are never dropped,
/// so an untouched message always encodes back to the bytes it was read from.
class WireMessage {
public:
    struct Value {
        enum Type : quint8 { Varint, Fixed64, Bytes, Fixed32 };
        Type type = Varint;
        quint64 number = 0;
        QByteArray bytes;
        static Value varint(quint64 v) { return {Varint, v, {}}; }
        static Value fixed64(double v);
        static Value fixed32(float v);
        static Value data(QByteArray d) { return {Bytes, 0, std::move(d)}; }
        bool operator==(const Value &) const = default;
    };
    struct Field {
        int number = 0;
        Value value;
        bool operator==(const Field &) const = default;
    };
    QList<Field> fields;

    /// Nothing when the bytes are not a message; `error` then says why.
    static std::optional<WireMessage> parse(const QByteArray &data, QString *error = nullptr);
    QByteArray encoded() const;
    bool operator==(const WireMessage &) const = default;
    bool isEmpty() const { return fields.isEmpty(); }

    // Reading. Of a repeated field the single-value readers take the last one, as protobuf does.
    QList<Value> values(int n) const;
    bool has(int n) const;
    std::optional<QByteArray> data(int n) const;
    std::optional<QString> string(int n) const;
    std::optional<qint64> integer(int n) const;
    bool boolean(int n) const { return integer(n).value_or(0) != 0; }
    std::optional<double> real(int n) const;      ///< fixed64
    std::optional<float> single(int n) const;     ///< fixed32
    std::optional<WireMessage> message(int n) const;
    QList<WireMessage> messages(int n) const;
    std::optional<WireMessage> at(std::initializer_list<int> path) const;

    // Writing. Each setter replaces in place, or inserts in field order. Nothing removes the field.
    void set(int n, std::optional<Value> value);
    void remove(int n) { set(n, std::nullopt); }
    void setData(int n, const std::optional<QByteArray> &v);
    void setString(int n, const std::optional<QString> &v);
    void setInt(int n, std::optional<qint64> v);
    void setBool(int n, bool v);                  ///< false removes the field, as protobuf writes it
    void setReal(int n, std::optional<double> v);
    void setSingle(int n, std::optional<float> v);
    void setMessage(int n, const std::optional<WireMessage> &v);
    /// Replaces every occurrence of a repeated field, keeping its position in the message.
    void setMessages(int n, const QList<WireMessage> &v);
    /// Edits a nested message along a path, creating missing levels.
    void edit(std::initializer_list<int> path, const std::function<void(WireMessage &)> &change);

private:
    const Value *last(int n) const;
    void editAt(const int *path, qsizetype count, const std::function<void(WireMessage &)> &change);
};

} // namespace amvon
