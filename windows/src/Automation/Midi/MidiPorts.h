#pragma once
#include "MidiMessage.h"
#include <functional>
#include <memory>

namespace amvon {

/// The MIDI devices of this computer. One implementation for each system: WinMM on Windows, CoreMIDI for development on a Mac.
class MidiPorts {
public:
    struct Device { QString id, name; bool operator==(const Device &) const = default; };
    /// Everything is called on the main thread.
    struct Listener {
        std::function<void(const MidiMessage &, const QString &device)> received;
        /// Devices came or went.
        std::function<void()> changed;
    };
    virtual ~MidiPorts() = default;
    virtual QList<Device> inputs() const = 0;
    virtual QList<Device> outputs() const = 0;
    /// Listens to these inputs and no others. Returns what did not work, one line for each.
    virtual QStringList listen(const QList<Device> &devices) = 0;
    /// Keeps these outputs open, so that a message leaves at once.
    virtual QStringList openOutputs(const QList<Device> &devices) = 0;
    /// To the open outputs, and to programs that are connected to this one where the system has such a thing.
    virtual void send(const QByteArray &message) = 0;
    /// Something other programs can connect to without a driver.
    virtual bool hasOwnPort() const = 0;

    /// Nothing and an `error` when the system's MIDI does not start. `name`: of the own port.
    static std::unique_ptr<MidiPorts> open(const Listener &l, const QString &name, QString *error);
};

} // namespace amvon
