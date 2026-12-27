#include "MidiService.h"

namespace amvon {

void MidiService::setSettings(const MidiSettings &v)
{
    if (v == s && bool(ports) == v.isOn) return;
    s = v;
    if (s.isOn && !ports) {
        MidiPorts::Listener l;
        l.received = [this](const MidiMessage &m, const QString &d) { handle(m, d); };
        l.changed = [this] { connectDevices(); };
        trouble.clear();
        ports = open(l, portName, &trouble);
    } else if (!s.isOn && ports) {
        ports.reset();
        ins.clear();
        outs.clear();
        held.clear();
        trouble.clear();
        learn({});
        emit devicesChanged();
    }
    connectDevices();
}
void MidiService::connectDevices()
{
    if (!ports) { emit devicesChanged(); return; }
    const auto i = ports->inputs(), o = ports->outputs();
    QList<MidiPorts::Device> heard, sending;
    for (const auto &d : i) if (!s.mutedInputs.contains(d.name)) heard.append(d);
    for (const auto &d : o) if (s.outputs.contains(d.name)) sending.append(d);
    const auto problems = (ports->listen(heard) + ports->openOutputs(sending)).join(u'\n');
    if (i == ins && o == outs && problems == trouble) return;
    ins = i;
    outs = o;
    trouble = problems;
    emit devicesChanged();
}
void MidiService::learn(std::function<void(const MidiMessage &, const QString &)> f)
{
    if (!f && !learning) return;
    learning = std::move(f);
    emit learningChanged();
}
void MidiService::handle(const MidiMessage &m, const QString &device)
{
    using K = MidiMessage::Kind;
    if (received) received(m);
    if (m.kind != K::Note && m.kind != K::Control && m.kind != K::Program) return;
    // A pedal or fader sends many values; it acts once, when it passes the middle.
    bool fires = true;
    if (m.kind == K::Control) {
        const QString key = QStringLiteral("%1/%2/%3").arg(device).arg(m.channel).arg(m.number);
        fires = m.value >= 64 && !held.contains(key);
        if (m.value >= 64) held.insert(key); else held.remove(key);
    }
    last = m.title();
    lastFrom = device;
    emit lastChanged();
    if (!fires) return;
    if (learning) {
        const auto f = std::exchange(learning, {});
        f(m, device);
        emit learningChanged();
        return;
    }
    const auto mappings = s.mappings;
    for (const auto &x : mappings) if (x.command && run && x.matches(m, device)) run(*x.command);
}
bool MidiService::send(const QList<int> &bytes)
{
    const auto parts = MidiMessage::split(MidiMessage::bytesOf(bytes));
    if (!ports || !parts) return false;
    for (const auto &p : *parts) ports->send(p);
    return true;
}

} // namespace amvon
