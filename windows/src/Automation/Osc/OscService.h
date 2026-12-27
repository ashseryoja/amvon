#pragma once
#include "Automation/Network/Interfaces.h"
#include "Core/Json.h"
#include "Osc.h"
#include <QObject>
#include <QUdpSocket>
#include <functional>

namespace amvon {

struct OscSettings {
    bool isOn = false;
    int port = 8421;
    QString interface_ = QStringLiteral("lo0");
    /// Addresses that may send. Nobody else is heard; there is no password in this protocol.
    QStringList allowed{QStringLiteral("127.0.0.1")};
    template<class V, class S> static void fields(V &v, S &s) { v("isOn", s.isOn); v("port", s.port); v("interface", s.interface_); v("allowed", s.allowed); }
    bool operator==(const OscSettings &) const = default;
};

/// Receives datagrams on one chosen network and passes on those from the allowed addresses.
class OscService : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    enum class Kind { Off, On, Failed };
    std::function<void(const OscMessage &)> receive;
    Kind state() const { return kind; }
    const QString &address() const { return where; }
    quint16 port() const { return socket ? socket->localPort() : 0; }
    const QString &problem() const { return trouble; }
    const QString &last() const { return lastText; }
    bool lastAccepted() const { return accepted; }
    void apply(const OscSettings &s, const QList<NetworkPlace> &places = NetworkPlace::all());
signals:
    void changed();
    void lastChanged();
private:
    void read();
    std::unique_ptr<QUdpSocket> socket;
    QStringList allowed;
    Kind kind = Kind::Off;
    QString where, trouble, lastText;
    bool accepted = false;
};

} // namespace amvon
