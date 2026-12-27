#pragma once
#include <QList>
#include <QString>
#include <functional>
#include <memory>

namespace amvon {

/// A network connection of this computer that a service can be bound to.
struct NetworkPlace {
    /// `lo0` for this computer itself on every system, otherwise the system's own name.
    QString name;
    QString title, address;
    bool isLocal() const { return name == QStringLiteral("lo0"); }
    /// The IPv4 connections that are up, this computer itself last.
    static QList<NetworkPlace> all();
    /// Name other devices on the network can use, such as `studio.local`.
    static QString localName();
    bool operator==(const NetworkPlace &) const = default;
};

bool isAddress(const QString &s);

/// Tells when connections of this computer come and go. Calls `changed` on the main thread, perhaps without a reason.
class NetworkWatch {
public:
    explicit NetworkWatch(std::function<void()> changed);
    ~NetworkWatch();
private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace amvon
