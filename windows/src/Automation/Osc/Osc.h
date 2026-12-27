#pragma once
#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <optional>
#include <variant>

namespace amvon {

/// Open Sound Control 1.0 messages and bundles.
struct OscMessage {
    using Value = std::variant<qint64, double, QString, bool>;
    QString address;
    QList<Value> values;
    static constexpr qsizetype maxPacket = 8 << 10;

    /// Nothing for anything that is not well formed: datagrams can come from anyone.
    static std::optional<QList<OscMessage>> parse(const QByteArray &packet);
    QByteArray encoded() const;
    /// The remote action this message asks for, or nothing when it is not one of ours. Buttons send 1 when pressed and 0 when released; only the press counts.
    std::optional<QJsonObject> action() const;
    bool operator==(const OscMessage &) const = default;
};

} // namespace amvon
