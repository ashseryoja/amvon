#pragma once
#include "Core/Models.h"
#include "MidiPorts.h"
#include <QObject>
#include <QSet>

namespace amvon {

struct MidiMapping {
    QUuid id = QUuid::createUuid();
    bool isOn = true;
    std::optional<QString> device; ///< nothing: any
    std::optional<int> channel;    ///< nothing: any
    MidiMessage::Kind kind = MidiMessage::Kind::Note;
    int number = 0;
    std::optional<Command> command;
    bool matches(const MidiMessage &m, const QString &from) const { return isOn && kind == m.kind && number == m.number && (!channel || *channel == m.channel) && (!device || *device == from); }
    template<class V, class S> static void fields(V &v, S &s) { v("id", s.id); v("isOn", s.isOn); v("device", s.device); v("channel", s.channel); v("kind", s.kind); v("number", s.number); v("command", s.command); }
    bool operator==(const MidiMapping &) const = default;
};
struct MidiSettings {
    bool isOn = false;
    QList<MidiMapping> mappings;
    /// Kept by name, so a device is recognised after it is plugged in again.
    QStringList mutedInputs, outputs;
    template<class V, class S> static void fields(V &v, S &s) { v("isOn", s.isOn); v("mappings", s.mappings); v("mutedInputs", s.mutedInputs); v("outputs", s.outputs); }
    bool operator==(const MidiSettings &) const = default;
};

/// Devices, input and output, learning, and what notes and controls do.
class MidiService : public QObject {
    Q_OBJECT
public:
    explicit MidiService(QObject *parent = nullptr, const QString &portName = QStringLiteral("Amvon")) : QObject(parent), portName(portName) {}
    std::function<void(const Command &)> run;
    std::function<void(const MidiMessage &)> received;
    /// Set in tests: devices that are not there.
    std::function<std::unique_ptr<MidiPorts>(const MidiPorts::Listener &, const QString &, QString *)> open = &MidiPorts::open;

    const MidiSettings &settings() const { return s; }
    void setSettings(const MidiSettings &v);
    const QList<MidiPorts::Device> &inputs() const { return ins; }
    const QList<MidiPorts::Device> &outputs() const { return outs; }
    const QString &problem() const { return trouble; }
    const QString &lastReceived() const { return last; }
    const QString &lastDevice() const { return lastFrom; }
    bool hasOwnPort() const { return ports && ports->hasOwnPort(); }
    /// Takes the next usable message instead of running what it is mapped to.
    void learn(std::function<void(const MidiMessage &, const QString &)> f);
    bool isLearning() const { return bool(learning); }
    void handle(const MidiMessage &m, const QString &device);
    bool send(const QList<int> &bytes);
signals:
    void devicesChanged();
    void lastChanged();
    void learningChanged();
private:
    void connectDevices();
    QString portName, trouble, last, lastFrom;
    MidiSettings s;
    std::unique_ptr<MidiPorts> ports;
    QList<MidiPorts::Device> ins, outs;
    QSet<QString> held;
    std::function<void(const MidiMessage &, const QString &)> learning;
};

} // namespace amvon
