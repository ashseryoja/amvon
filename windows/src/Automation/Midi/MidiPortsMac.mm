#include "MidiPorts.h"
#include <CoreMIDI/CoreMIDI.h>
#include <QCoreApplication>
#include <QHash>
#include <QMutex>
#include <QPointer>

namespace amvon {

namespace {

QString text(CFStringRef s)
{
    if (!s) return {};
    const auto r = QString::fromCFString(s);
    CFRelease(s);
    return r;
}

class CoreMidi : public QObject, public MidiPorts {
public:
    CoreMidi(const Listener &l, const QString &name) : listener(l), ownName(name) {}
    ~CoreMidi() override { if (client) MIDIClientDispose(client); }

    QString start()
    {
        const auto check = [](OSStatus r, const char *what) { return r == noErr ? QString() : QStringLiteral("MIDI could not %1 (code %2).").arg(QLatin1StringView(what)).arg(r); };
        const auto name = ownName.toCFString();
        QString e = check(MIDIClientCreateWithBlock(CFSTR("Amvon"), &client, ^(const MIDINotification *n) {
            if (n->messageID == kMIDIMsgSetupChanged) QMetaObject::invokeMethod(this, [this] { listener.changed(); }, Qt::QueuedConnection);
        }), "start");
        if (e.isEmpty()) e = check(MIDIInputPortCreate(client, CFSTR("Input"), &CoreMidi::read, this, &input), "open its input");
        if (e.isEmpty()) e = check(MIDIOutputPortCreate(client, CFSTR("Output"), &output), "open its output");
        if (e.isEmpty()) { MIDIDestinationCreate(client, name, &CoreMidi::read, this, &ownIn); MIDISourceCreate(client, name, &ownOut); }
        CFRelease(name);
        return e;
    }
    QList<Device> inputs() const override { return list(MIDIGetNumberOfSources(), MIDIGetSource, ownOut); }
    QList<Device> outputs() const override { return list(MIDIGetNumberOfDestinations(), MIDIGetDestination, ownIn); }
    QStringList listen(const QList<Device> &devices) override
    {
        QHash<MIDIEndpointRef, QString> wanted;
        for (const auto &d : devices) wanted.insert(MIDIEndpointRef(d.id.toUInt()), d.name);
        QMutexLocker l(&lock);
        const auto before = names;
        names = wanted;
        l.unlock();
        for (auto i = before.begin(); i != before.end(); ++i) if (!wanted.contains(i.key())) MIDIPortDisconnectSource(input, i.key());
        for (auto i = wanted.begin(); i != wanted.end(); ++i) if (!before.contains(i.key())) MIDIPortConnectSource(input, i.key(), reinterpret_cast<void *>(uintptr_t(i.key())));
        return {};
    }
    QStringList openOutputs(const QList<Device> &devices) override
    {
        targets.clear();
        for (const auto &d : devices) targets.append(MIDIEndpointRef(d.id.toUInt()));
        return {};
    }
    void send(const QByteArray &message) override
    {
        QByteArray room(message.size() + 256, '\0');
        auto *packets = reinterpret_cast<MIDIPacketList *>(room.data());
        auto *p = MIDIPacketListInit(packets);
        if (!MIDIPacketListAdd(packets, room.size(), p, 0, message.size(), reinterpret_cast<const Byte *>(message.constData()))) return;
        for (const auto t : std::as_const(targets)) MIDISend(output, t, packets);
        if (ownOut) MIDIReceived(ownOut, packets);
    }
    bool hasOwnPort() const override { return ownIn != 0; }

private:
    static QList<Device> list(ItemCount n, MIDIEndpointRef (*at)(ItemCount), MIDIEndpointRef own)
    {
        QList<Device> r;
        for (ItemCount i = 0; i < n; ++i) {
            const auto e = at(i);
            if (!e || e == own) continue;
            CFStringRef s = nullptr;
            MIDIObjectGetStringProperty(e, kMIDIPropertyDisplayName, &s);
            const auto name = text(s);
            r.append({QString::number(e), name.isEmpty() ? QStringLiteral("MIDI device") : name});
        }
        return r;
    }
    /// On CoreMIDI's own thread.
    static void read(const MIDIPacketList *packets, void *me, void *source)
    {
        auto *self = static_cast<CoreMidi *>(me);
        const auto from = MIDIEndpointRef(uintptr_t(source));
        QList<MidiMessage> all;
        QString name;
        {
            const QMutexLocker l(&self->lock);
            name = self->names.value(from, self->ownName);
            auto &stream = self->streams[from]; // one for each device, because a long message arrives in several parts
            const auto *p = &packets->packet[0];
            for (UInt32 i = 0; i < packets->numPackets; ++i, p = MIDIPacketNext(p)) all += stream.read(QByteArray(reinterpret_cast<const char *>(p->data), p->length));
        }
        if (!all.isEmpty()) QMetaObject::invokeMethod(self, [self, all, name] { for (const auto &m : all) self->listener.received(m, name); }, Qt::QueuedConnection);
    }

    Listener listener;
    QString ownName;
    MIDIClientRef client = 0;
    MIDIPortRef input = 0, output = 0;
    MIDIEndpointRef ownIn = 0, ownOut = 0;
    QMutex lock;
    QHash<MIDIEndpointRef, QString> names;
    QHash<MIDIEndpointRef, MidiStream> streams;
    QList<MIDIEndpointRef> targets;
};

} // namespace

std::unique_ptr<MidiPorts> MidiPorts::open(const Listener &l, const QString &name, QString *error)
{
    auto p = std::make_unique<CoreMidi>(l, name);
    const auto e = p->start();
    if (error) *error = e;
    return e.isEmpty() ? std::move(p) : nullptr;
}

} // namespace amvon
