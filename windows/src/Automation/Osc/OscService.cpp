#include "OscService.h"
#include <QNetworkDatagram>
#include <algorithm>

namespace amvon {

void OscService::apply(const OscSettings &s, const QList<NetworkPlace> &places)
{
    socket.reset();
    allowed = s.allowed;
    trouble.clear();
    kind = Kind::Off;
    if (s.isOn) {
        kind = Kind::Failed;
        const auto i = std::find_if(places.begin(), places.end(), [&](const auto &p) { return p.name == s.interface_; });
        if (i == places.end()) trouble = QStringLiteral("The chosen network is not connected now.");
        else {
            socket = std::make_unique<QUdpSocket>();
            connect(socket.get(), &QUdpSocket::readyRead, this, &OscService::read);
            if (socket->bind(QHostAddress(i->address), quint16(s.port), QAbstractSocket::DontShareAddress)) {
                kind = Kind::On;
                where = i->address;
            } else {
                const bool taken = socket->error() == QAbstractSocket::AddressInUseError;
                socket.reset();
                trouble = taken ? QStringLiteral("Port %1 is already used by another program. Choose another port.").arg(s.port) : QStringLiteral("Could not listen on port %1.").arg(s.port);
            }
        }
    }
    emit changed();
}
void OscService::read()
{
    for (int i = 0; i < 64 && socket && socket->hasPendingDatagrams(); ++i) {
        const auto d = socket->receiveDatagram(OscMessage::maxPacket + 1);
        const auto from = d.senderAddress().toString();
        const auto messages = allowed.contains(from) ? OscMessage::parse(d.data()) : std::nullopt;
        accepted = messages.has_value();
        if (!messages) { lastText = QStringLiteral("Ignored a message from %1").arg(from); continue; }
        for (const auto &m : *messages) {
            lastText = QStringLiteral("%1 from %2").arg(m.address, from);
            if (receive) receive(m);
            if (!socket) break; // what it did switched this off
        }
    }
    emit lastChanged();
    if (socket && socket->hasPendingDatagrams()) QMetaObject::invokeMethod(this, &OscService::read, Qt::QueuedConnection);
}

} // namespace amvon
