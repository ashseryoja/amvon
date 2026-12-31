#include "AutomationModel.h"
#include "Core/System.h"
#include <QClipboard>
#include <QGuiApplication>
#include <QtConcurrentRun>

namespace amvon {

namespace {
AutomationModel *shared = nullptr;
}
QVariant commandValue(const std::optional<Command> &c) { return c ? QVariant::fromValue(*c) : QVariant(); }
std::optional<Command> commandOf(const QVariant &v) { return v.metaType() == QMetaType::fromType<Command>() ? std::optional(v.value<Command>()) : std::nullopt; }

AutomationModel::AutomationModel(AppContext *c, QObject *parent)
    : QObject(parent), context(c), text(c), saved(*c->workspace(), QStringLiteral("automation")), now(saved.items().value(0)), api(c), auth(now.access), timecode(c->live()), recorder(c), player(c, &recorder), scheduler(*c->workspace(), now.scheduleLimit), events(scheduler.store, QStringLiteral("event"), calendarUndo), server(std::make_unique<NetworkServer>(&auth))
{
    shared = this;
    known = findPlaces();
    connectAll();
    if (now.network.isOn) startServer();
    midi.setSettings(now.midi);
    osc.apply(now.osc, known);
    timecode.setSettings(now.timecode);
    keepAwake();
    scheduler.check();
}
AutomationModel::~AutomationModel()
{
    server.reset(); // its thread calls into this
    if (shared == this) shared = nullptr;
}
AutomationModel *AutomationModel::instance() { return shared; }
AutomationModel *AutomationModel::create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(shared, QJSEngine::CppOwnership); return shared; }

void AutomationModel::connectAll()
{
    // From other threads everything comes through the event loop, in its order.
    const auto here = [this](auto f) { QMetaObject::invokeMethod(this, std::move(f), Qt::QueuedConnection); };
    auth.changed = [this, here](const AccessRecord &r) { here([this, r] { change([&](auto &s) { s.access = r; }); emit accessChanged(); }); };
    server->handler = [this, here](const HttpRequest &r, const PairedDevice &d, NetworkServer::Answer a) { here([this, r, d, a] { api.handle(r, d, a); }); };
    server->socketHandler = [this, here](const QByteArray &t, const PairedDevice &d, NetworkServer::Reply a) { here([this, t, d, a] { a(api.handleSocket(t, d)); }); };
    server->stateChanged = [this, here](const NetworkServer::State &s) { here([this, s] { setState(s); }); };
    server->socketsChanged = [this, here](const QHash<QUuid, int> &s) { here([this, s] { open = s; api.setWatched(!s.isEmpty()); emit socketsChanged(); }); };
    api.publish = [this](const QByteArray &topic, const QByteArray &data) { if (server) server->publish(topic, data); };

    midi.run = [this](const Command &c) { context->commands()->run(c); };
    midi.received = [this](const MidiMessage &m) { timecode.midi(m); };
    osc.receive = [this](const OscMessage &m) {
        QString problem;
        if (const auto a = m.action()) { try { api.actions.run(*a); } catch (const ActionError &e) { problem = e.message; } }
        else problem = m.address + QStringLiteral(" is not a known address");
        if (problem == oscProblem) return;
        oscProblem = problem;
        emit oscProblemChanged();
    };
    timecode.followed = [this](std::optional<double> t) { if (timecode.settings().isFollowed) player.follow(t); };
    scheduler.run = [this](const Command &c) { return context->commands()->run(c); };
    scheduler.title = [this](const Command &c) { return text.title(c); };
    connect(&timecode, &TimecodeService::settingsChanged, this, [this] { change([&](auto &s) { s.timecode = timecode.settings(); }); });
    connect(&scheduler, &Scheduler::limitChanged, this, [this] { change([&](auto &s) { s.scheduleLimit = scheduler.limit(); }); });
    connect(&saved, &StoreBase::replaced, this, [this] {
        midiUndo.clear();
        const auto old = std::exchange(now, saved.items().value(0));
        if (now.access != old.access) { auth.use(now.access); emit accessChanged(); }
        timecode.setSettings(now.timecode);
        scheduler.setLimit(now.scheduleLimit);
        apply(old);
        emit settingsChanged();
    });
    connect(&player, &TimelinePlayer::playingChanged, this, &AutomationModel::keepAwake);
    connect(&scheduler, &Scheduler::changed, this, &AutomationModel::keepAwake);
    connect(&timecode, &TimecodeService::stateChanged, this, &AutomationModel::keepAwake);
    context->commands()->add([this](const Command &c) {
        if (c.kind == Command::Kind::Midi) return midi.send(c.bytes);
        return c.kind == Command::Kind::Timeline && player.handle(c.text, c.on);
    });
    // Wi-Fi may come and go; a chosen network is picked up again when it returns.
    watch = std::make_unique<NetworkWatch>([this] { checkPlaces(); });
}
void AutomationModel::change(const std::function<void(AutomationSettings &)> &f)
{
    auto next = now;
    f(next);
    if (next == now) return;
    const auto old = std::exchange(now, next);
    saved.set({now});
    apply(old);
    emit settingsChanged();
}
void AutomationModel::editLines(const QString &name, const std::function<void(QList<MidiMapping> &)> &f, const QString &key)
{
    const auto old = now.midi.mappings;
    auto next = old;
    f(next);
    midiUndo.change<QList<MidiMapping>>(name, key, old, next, [this](const auto &l) { change([&](auto &s) { s.midi.mappings = l; }); });
}
void AutomationModel::apply(const AutomationSettings &old)
{
    if (now.network != old.network) { if (now.network.isOn) startServer(); else { isMissing = false; server->stop(); } }
    if (now.midi != old.midi) midi.setSettings(now.midi);
    if (now.osc != old.osc) osc.apply(now.osc, known);
    if (now.network != old.network || now.osc != old.osc) lookAtFirewall();
    keepAwake();
}
void AutomationModel::keepAwake()
{
    // Without this the system slows timers down while the windows are covered, and cues would come late.
    const bool needed = now.network.isOn || now.osc.isOn || now.midi.isOn || player.isPlaying() || timecode.isOn() || scheduler.next();
    if (needed && !awake) awake = keepTimersExact("Remote control and scheduled commands");
    else if (!needed) awake.reset();
}
void AutomationModel::checkPlaces()
{
    const auto next = findPlaces();
    if (next == known) return;
    const auto address = [](const QList<NetworkPlace> &l, const QString &n) { for (const auto &p : l) if (p.name == n) return p.address; return QString(); };
    const auto old = std::exchange(known, next);
    const auto &n = now.network;
    if (n.isOn && !n.place.isEmpty() && address(old, n.place) != address(known, n.place)) startServer();
    if (now.osc.isOn && address(old, now.osc.interface_) != address(known, now.osc.interface_)) osc.apply(now.osc, known);
    emit placesChanged();
    lookAtFirewall();
}

// MARK: Server

void AutomationModel::startServer()
{
    if (!auth.isReady() && making.isEmpty()) newCode(Role::Control);
    const auto &n = now.network;
    QString address;
    isMissing = !n.place.isEmpty();
    for (const auto &p : std::as_const(known)) if (p.name == n.place) { address = p.address; isMissing = false; }
    const auto name = NetworkPlace::localName();
    if (isMissing) { server->stop(); setState({}); }
    else server->start(address, quint16(n.port), name.isEmpty() ? QStringList() : QStringList{name});
}
void AutomationModel::setState(const NetworkServer::State &s)
{
    using Kind = NetworkServer::State::Kind;
    const auto next = isMissing && s.kind == Kind::Stopped ? NetworkServer::State{Kind::Failed, 0, QStringLiteral("The chosen network is not connected now.")} : s;
    if (next == state) return;
    state = next;
    emit serverChanged();
    if (state.kind == Kind::Running) lookAtFirewall();
}
QStringList AutomationModel::addresses() const
{
    if (state.kind != NetworkServer::State::Kind::Running) return {};
    const auto &n = now.network.place;
    const auto url = [&](const QString &host) { return QStringLiteral("http://%1:%2/").arg(host).arg(state.port); };
    QStringList l;
    for (const auto &p : known) if (n.isEmpty() ? !p.isLocal() : p.name == n) l.append(url(p.address));
    if (l.isEmpty()) l.append(url(QStringLiteral("127.0.0.1")));
    if (const auto name = NetworkPlace::localName(); n != u"lo0" && !name.isEmpty()) l.append(url(name));
    return l;
}
void AutomationModel::lookAtFirewall()
{
    QtConcurrent::run(askFirewall).then(this, [this](const FirewallState &s) { if (s == wall) return; wall = s; emit firewallChanged(); });
}

// MARK: Access

void AutomationModel::newCode(Role r) { setSecret(r, StoredSecret::newCode(), true); }
void AutomationModel::setSecret(Role r, const QString &word, bool isCode)
{
    const int mine = ++turn[r];
    making.insert(r);
    emit accessChanged();
    QtConcurrent::run([word, isCode] { return StoredSecret(word, isCode); }).then(this, [this, r, word, isCode, mine](const StoredSecret &s) {
        if (mine != turn.value(r)) return; // another one was asked for meanwhile
        making.remove(r);
        if (isCode) codes[r] = word; else codes.remove(r);
        auth.set(s, r);
        emit accessChanged();
    });
}
void AutomationModel::turnOff(Role r)
{
    ++turn[r];
    making.remove(r);
    codes.remove(r);
    auth.set({}, r);
    QSet<QUuid> gone;
    for (const auto &d : auth.snapshot().devices) if (d.role == r) gone.insert(d.id);
    auth.revoke(gone);
    emit accessChanged();
}
void AutomationModel::finish()
{
    timecode.stop();
    player.pause();
    server->stop();
    saved.flush();
    scheduler.store.flush();
    player.library.store.flush();
}

// MARK: For the views

QString AutomationModel::title(const QVariant &v) const { const auto c = commandOf(v); return c ? text.title(*c) : QString(); }
QString AutomationModel::symbol(const QVariant &v) { const auto c = commandOf(v); return c ? CommandText::symbol(*c) : QStringLiteral("plus"); }
std::function<void(const QString &)> AutomationModel::toClipboard = [](const QString &s) { QGuiApplication::clipboard()->setText(s); };
void AutomationModel::copy(const QString &s) { toClipboard(s); }

} // namespace amvon
