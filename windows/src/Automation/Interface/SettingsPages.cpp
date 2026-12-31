#include "SettingsPages.h"
#include "DateWords.h"
#include <QFileInfo>
#include <QGuiApplication>
#include <QMediaDevices>
#include <algorithm>

namespace amvon {

using namespace Qt::StringLiterals;

namespace {
QDateTime minute(QDateTime t) { t.setTime(QTime(t.time().hour(), t.time().minute())); return t; }
QVariantMap choice(const QVariant &value, const QString &title) { return {{u"value"_s, value}, {u"title"_s, title}}; }
}

StateWords firewallWords(const FirewallState &s, bool isListening, bool isLocal)
{
    using Rule = FirewallState::Rule;
    if (s.rule == Rule::Unknown || isLocal) return {};
    const auto programs = u"Firewall settings…"_s, networks = u"Network settings…"_s;
    if (s.rule == Rule::Blocked) return {u"problem"_s, u"The Windows firewall keeps other devices away from Amvon. Allow Amvon there for private networks."_s, programs};
    if (s.rule == Rule::Allowed) {
        if (s.fits) return {};
        return s.isPublic ? StateWords{u"problem"_s, u"Windows treats this network as public and keeps other devices away. If you trust it, mark it as private."_s, networks}
                          : StateWords{u"problem"_s, u"The Windows firewall lets Amvon through on another kind of network only."_s, programs};
    }
    if (isListening) return {u"busy"_s, u"The Windows firewall has not let Amvon through yet. Choose Allow in its question, or allow Amvon in its settings."_s, programs};
    return s.isPublic ? StateWords{u"off"_s, u"Windows will ask whether Amvon may use the network. Choose Allow. It treats this network as public now: mark it as private first if you trust it."_s, networks}
                      : StateWords{u"off"_s, u"Windows will ask whether Amvon may use the network. Choose Allow, or other devices cannot reach it."_s, {}};
}
QVariantList placeChoices(const QList<NetworkPlace> &places, const QString &chosen)
{
    QVariantList l;
    bool isThere = chosen.isEmpty();
    for (const auto &p : places) { l.append(choice(p.name, p.isLocal() ? u"This computer only"_s : u"%1 (%2)"_s.arg(p.title, p.address))); isThere |= p.name == chosen; }
    if (!isThere) l.append(choice(chosen, chosen + u", not connected"_s));
    return l;
}

// MARK: Network

NetworkPage::NetworkPage(QObject *parent) : QObject(parent), model(AutomationModel::instance())
{
    for (const auto s : {&AutomationModel::settingsChanged, &AutomationModel::serverChanged, &AutomationModel::socketsChanged, &AutomationModel::placesChanged, &AutomationModel::accessChanged, &AutomationModel::firewallChanged}) connect(model, s, this, &NetworkPage::update);
    // Coming back from the question of Windows or from its settings: what does it say now?
    connect(qGuiApp, &QGuiApplication::focusWindowChanged, this, [this](QWindow *w) { if (w) model->lookAtFirewall(); });
    model->lookAtFirewall();
    update();
}
void NetworkPage::update()
{
    auto list = model->settings().access.devices;
    std::stable_sort(list.begin(), list.end(), [](const auto &a, const auto &b) { return a.lastSeen > b.lastSeen; });
    const auto words = DateWords::here();
    QList<RowList::Row> rows;
    for (const auto &d : std::as_const(list)) rows.append({d.id.toString(QUuid::WithoutBraces), {d.name, (d.role == Role::Control ? u"Remote control"_s : u"View only"_s) + u", paired "_s + words.moment(minute(d.created.date())), model->sockets().contains(d.id)}});
    devices.setRows(rows);
    emit changed();
}
QVariantList NetworkPage::places() const { return QVariantList{choice(QString(), u"Every network"_s)} + placeChoices(model->places(), place()); }
QVariantMap NetworkPage::state() const
{
    using Kind = NetworkServer::State::Kind;
    const auto &s = model->serverState();
    const auto n = model->sockets().size();
    switch (s.kind) {
    case Kind::Stopped: break;
    case Kind::Starting: return StateWords{u"busy"_s, u"Starting…"_s, {}}.map();
    case Kind::Running: return StateWords{u"good"_s, n ? u"On, connected now: %1"_s.arg(n) : u"On, nobody is connected"_s, {}}.map();
    case Kind::Failed: return StateWords{u"problem"_s, s.problem, {}}.map();
    }
    return StateWords{u"off"_s, u"Off"_s, {}}.map();
}
QVariantMap NetworkPage::wall() const { return firewallWords(model->firewallState(), isRunning(), place() == u"lo0").map(); }
QVariantMap NetworkPage::access(Role r) const
{
    const auto &a = model->settings().access;
    const auto &secret = r == Role::Control ? a.control : a.view;
    return {{u"state"_s, !secret ? u"Off"_s : secret->isCode ? u"Code is set"_s : u"Password is set"_s}, {u"code"_s, model->code(r)}, {u"isSet"_s, secret.has_value()}, {u"isMaking"_s, model->isMaking(r)}};
}
bool NetworkPage::setPassword(const QString &role, const QString &password)
{
    if (password.size() < 8 || password.toUtf8().size() > 200) return false;
    model->setPassword(password, role == u"view" ? Role::View : Role::Control);
    return true;
}
void NetworkPage::forgetAll()
{
    QSet<QUuid> all;
    for (const auto &d : model->settings().access.devices) all.insert(d.id);
    model->auth.revoke(all);
}
void NetworkPage::helpWithFirewall(const QString &action) { if (action.startsWith(u"Network")) firewall::openNetworkSettings(); else firewall::openSettings(); }

// MARK: MIDI

MidiPage::MidiPage(QObject *parent) : QObject(parent), model(AutomationModel::instance())
{
    connect(model, &AutomationModel::settingsChanged, this, &MidiPage::update);
    connect(&model->midi, &MidiService::devicesChanged, this, &MidiPage::update);
    connect(&model->midi, &MidiService::lastChanged, this, &MidiPage::lastChanged);
    update();
}
MidiPage::~MidiPage() { if (!learning.isEmpty()) model->midi.learn({}); }
void MidiPage::update()
{
    QList<RowList::Row> rows;
    for (const auto &m : model->settings().midi.mappings)
        rows.append({m.id.toString(QUuid::WithoutBraces), {m.isOn, m.kind == MidiMessage::Kind::Control ? u"control"_s : m.kind == MidiMessage::Kind::Program ? u"program"_s : u"note"_s, m.number, m.channel.value_or(0), MidiMessage::noteName(m.number), m.device.value_or(QString()), commandValue(m.command)}});
    lines.setRows(rows);
    emit changed();
}
QVariantList MidiPage::inputs() const
{
    QVariantList l;
    for (const auto &d : model->midi.inputs()) l.append(QVariantMap{{u"name"_s, d.name}, {u"on"_s, !model->settings().midi.mutedInputs.contains(d.name)}});
    return l;
}
QVariantList MidiPage::outputs() const
{
    QVariantList l;
    for (const auto &d : model->midi.outputs()) l.append(QVariantMap{{u"name"_s, d.name}, {u"on"_s, model->settings().midi.outputs.contains(d.name)}});
    return l;
}
void MidiPage::listenTo(const QString &d, bool on) { model->change([&](auto &s) { s.midi.mutedInputs.removeAll(d); if (!on) s.midi.mutedInputs.append(d); }); }
void MidiPage::sendTo(const QString &d, bool on) { model->change([&](auto &s) { s.midi.outputs.removeAll(d); if (on) s.midi.outputs.append(d); }); }
void MidiPage::add() { model->editLines(u"Add line"_s, [](auto &l) { MidiMapping m; m.number = 60; l.append(m); }); }
void MidiPage::remove(const QString &id)
{
    if (learning == id) learn(id);
    model->editLines(u"Delete line"_s, [&](auto &l) { l.removeIf([&](const auto &m) { return m.id == QUuid(id); }); });
    model->context->postUndoable(u"Deleted a line."_s, undo());
}
void MidiPage::edit(const QString &id, const std::function<void(MidiMapping &)> &f, const QString &what)
{
    model->editLines(u"Change line"_s, [&](auto &l) { for (auto &m : l) if (m.id == QUuid(id)) f(m); }, what.isEmpty() ? what : id + what);
}
void MidiPage::set(const QString &id, const QString &what, const QVariant &v)
{
    edit(id, [&](MidiMapping &m) {
        if (what == u"isOn") m.isOn = v.toBool();
        else if (what == u"kind") m.kind = v.toString() == u"control" ? MidiMessage::Kind::Control : v.toString() == u"program" ? MidiMessage::Kind::Program : MidiMessage::Kind::Note;
        else if (what == u"number") m.number = std::clamp(v.toInt(), 0, 127);
        else if (what == u"channel") m.channel = v.toInt() ? std::optional(v.toInt()) : std::nullopt;
        else if (what == u"device") m.device = v.toString().isEmpty() ? std::nullopt : std::optional(v.toString());
        else if (what == u"command") m.command = commandOf(v);
    }, what == u"number" ? what : QString());
}
void MidiPage::learn(const QString &id)
{
    const bool stops = learning == id;
    learning = stops ? QString() : id;
    std::function<void(const MidiMessage &, const QString &)> take;
    if (!stops) take = [this, id](const MidiMessage &m, const QString &device) {
        learning.clear();
        edit(id, [&](MidiMapping &x) { x.kind = m.kind; x.number = m.number; x.channel = m.channel; x.device = device; });
        emit learningChanged();
    };
    model->midi.learn(take);
    emit learningChanged();
}

// MARK: OSC

OscPage::OscPage(QObject *parent) : QObject(parent), model(AutomationModel::instance())
{
    for (const auto s : {&AutomationModel::settingsChanged, &AutomationModel::placesChanged, &AutomationModel::firewallChanged}) connect(model, s, this, &OscPage::changed);
    connect(&model->osc, &OscService::changed, this, &OscPage::changed);
    connect(&model->osc, &OscService::lastChanged, this, &OscPage::lastChanged);
    connect(model, &AutomationModel::oscProblemChanged, this, &OscPage::lastChanged);
    connect(qGuiApp, &QGuiApplication::focusWindowChanged, this, [this](QWindow *w) { if (w) model->lookAtFirewall(); });
    model->lookAtFirewall();
}
QVariantMap OscPage::state() const
{
    const auto &o = model->osc;
    if (o.state() == OscService::Kind::On) return StateWords{u"good"_s, u"Listening on %1, port %2"_s.arg(o.address()).arg(o.port()), {}}.map();
    if (o.state() == OscService::Kind::Failed) return StateWords{u"problem"_s, o.problem(), {}}.map();
    return StateWords{u"off"_s, u"Off"_s, {}}.map();
}
QVariantMap OscPage::wall() const { return firewallWords(model->firewallState(), model->osc.state() == OscService::Kind::On, place() == u"lo0").map(); }
QVariantList OscPage::examples()
{
    static const std::pair<const char *, const char *> all[] = {
        {"/amvon/next, /amvon/previous", "Change the slide"}, {"/amvon/slide 5", "Slide 5 of the presentation on air"}, {"/amvon/clear, /amvon/clear/media", "Clear everything or one layer"},
        {"/amvon/macro \"Name\"", "Also look, media and audio"}, {"/amvon/timer/start \"Name\"", "Also stop, reset, show and hide"}, {"/amvon/prop \"Name\" 1", "1 shows, 0 hides"},
        {"/amvon/transport/audio/toggle", "Also play, pause, seek and skip"},
    };
    QVariantList l;
    for (const auto &[a, w] : all) l.append(QVariantMap{{u"address"_s, QString::fromLatin1(a)}, {u"what"_s, QString::fromLatin1(w)}});
    return l;
}
bool OscPage::isAddress(const QString &s) { const auto t = s.trimmed(); return t.contains(u'.') && amvon::isAddress(t); }
bool OscPage::allow(const QString &s)
{
    if (!isAddress(s)) return false;
    model->change([&](auto &x) { if (!x.osc.allowed.contains(s.trimmed())) x.osc.allowed.append(s.trimmed()); });
    return true;
}

// MARK: Timecode

TimecodePage::TimecodePage(QObject *parent) : QObject(parent), model(AutomationModel::instance())
{
    auto *s = &model->timecode;
    connect(s, &TimecodeService::stateChanged, this, &TimecodePage::changed);
    connect(s, &TimecodeService::settingsChanged, this, &TimecodePage::changed);
    connect(s, &TimecodeService::currentChanged, this, &TimecodePage::timeChanged);
    connect(s, &TimecodeService::progressChanged, this, &TimecodePage::progressChanged);
    connect(model, &AutomationModel::settingsChanged, this, &TimecodePage::changed);
    connect(&model->player.library.store, &StoreBase::changed, this, &TimecodePage::update);
    connect(&model->player, &TimelinePlayer::playingChanged, this, &TimecodePage::update);
    const auto look = [this] {
        inputs = {choice(QString(), u"System default"_s)};
        for (const auto &d : AudioInput::all()) inputs.append(choice(d.id, d.name));
        emit devicesChanged();
    };
    connect(new QMediaDevices(this), &QMediaDevices::audioInputsChanged, this, look);
    look();
    update();
}
void TimecodePage::update()
{
    const auto &p = model->player;
    QList<Timeline> list;
    for (const auto &t : p.library.store.items()) if (t.followsTimecode) list.append(t);
    std::stable_sort(list.begin(), list.end(), [](const auto &a, const auto &b) { return a.timecodeStart < b.timecodeStart; });
    const auto text = [](double t) { return Timecode::fromTime(t, Timecode::Rate::Video30).text(); };
    QList<RowList::Row> rows;
    for (const auto &t : std::as_const(list)) rows.append({t.id.toString(QUuid::WithoutBraces), {TimelineLibrary::nameOf(p.library.file(t)), text(t.timecodeStart) + u" to "_s + text(t.timecodeStart + t.end()), p.isFollowing() && p.timeline() && p.timeline()->id == t.id}});
    timelines.setRows(rows);
}
QVariantMap TimecodePage::state() const
{
    using State = TimecodeService::State;
    switch (service().state()) {
    case State::Off: break;
    case State::Waiting: return StateWords{u"busy"_s, u"Waiting for timecode"_s, {}}.map();
    case State::Locked: { const auto &t = service().current(); return StateWords{u"good"_s, t ? u"Receiving, %1 frames per second"_s.arg(Timecode::title(t->rate)) : u"Receiving"_s, {}}.map(); }
    case State::Problem: return StateWords{u"problem"_s, service().problem(), {}}.map();
    }
    return StateWords{u"off"_s, u"Off"_s, {}}.map();
}
QString TimecodePage::source() const { return json::write(service().settings().source).toString(); }
void TimecodePage::setSource(const QString &v) { edit([&](auto &s) { json::read(QJsonValue(v), s.source); }); }
QString TimecodePage::file() const { const auto &f = service().settings().file; return f ? QFileInfo(*f).fileName() : QString(); }
QString TimecodePage::rate() const { const auto &r = service().settings().rate; return r ? json::write(*r).toString() : QString(); }
void TimecodePage::setRate(const QString &v) { edit([&](auto &s) { Timecode::Rate r{}; s.rate = json::read(QJsonValue(v), r) ? std::optional(r) : std::nullopt; }); }
QVariantList TimecodePage::rates()
{
    QVariantList l{choice(QString(), u"Automatic"_s)};
    for (const auto r : Timecode::rates()) l.append(choice(json::write(r).toString(), Timecode::title(r)));
    return l;
}

} // namespace amvon
