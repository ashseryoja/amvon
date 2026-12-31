#pragma once
#include "Calendar/Schedule.h"
#include "Core/EditedList.h"
#include "Core/Undo.h"
#include "Commands/CommandText.h"
#include "Midi/MidiService.h"
#include "Network/Api.h"
#include "Network/Firewall.h"
#include "Network/Interfaces.h"
#include "Network/Server.h"
#include "Osc/OscService.h"
#include "Time/TimecodeService.h"
#include "Timeline/Timeline.h"
#include <QQmlEngine>
#include <QSet>

namespace amvon {

struct NetworkSettings {
    bool isOn = false;
    int port = 8420;
    /// Empty: every network this computer is on.
    QString place;
    template<class V, class S> static void fields(V &v, S &s) { v("isOn", s.isOn); v("port", s.port); v("interface", s.place); }
    bool operator==(const NetworkSettings &) const = default;
};
/// Everything this module remembers, in one file next to the other settings.
struct AutomationSettings {
    NetworkSettings network;
    AccessRecord access;
    MidiSettings midi;
    OscSettings osc;
    TimecodeSettings timecode;
    double scheduleLimit = 300;
    template<class V, class S> static void fields(V &v, S &s) { v("network", s.network); v("access", s.access); v("midi", s.midi); v("osc", s.osc); v("timecode", s.timecode); v("scheduleLimit", s.scheduleLimit); }
    bool operator==(const AutomationSettings &) const = default;
};

/// Owns the services and keeps them in step with the settings. In QML: `Automation`.
class AutomationModel : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Automation)
    QML_SINGLETON
public:
    explicit AutomationModel(AppContext *context, QObject *parent = nullptr);
    ~AutomationModel() override;
    static AutomationModel *instance();
    static AutomationModel *create(QQmlEngine *, QJSEngine *);

    AppContext *const context;
    const CommandText text;
private:
    Store<AutomationSettings> saved;
    AutomationSettings now;
public:
    RemoteApi api;
    Auth auth;
    MidiService midi;
    OscService osc;
    TimecodeService timecode;
    ActionRecorder recorder;
    TimelinePlayer player;
    Scheduler scheduler;
    // What the calendar and the lines of the MIDI page have for Ctrl+Z, each in its own window.
    UndoHub calendarUndo, midiUndo;
    EditedList<ScheduledEvent> events;
private:
    std::unique_ptr<NetworkServer> server;
public:
    // Replaced in tests.
    std::function<QList<NetworkPlace>()> findPlaces = &NetworkPlace::all;
    std::function<FirewallState()> askFirewall = &firewall::state;
    /// The clipboard belongs to the user: tests keep away from it.
    static std::function<void(const QString &)> toClipboard;

    const AutomationSettings &settings() const { return now; }
    void change(const std::function<void(AutomationSettings &)> &f);
    /// The lines of the MIDI page, as one step of its undo. `key`: what is stepped or typed, see `UndoHub::goesOn`.
    void editLines(const QString &name, const std::function<void(QList<MidiMapping> &)> &f, const QString &key = {});
    const NetworkServer::State &serverState() const { return state; }
    /// How many windows each paired device has open now.
    const QHash<QUuid, int> &sockets() const { return open; }
    const QList<NetworkPlace> &places() const { return known; }
    void checkPlaces();
    /// Addresses people can type on a phone, the friendly one last.
    QStringList addresses() const;
    const QString &lastOscProblem() const { return oscProblem; }

    /// Codes made since the program started. They are not on disk, only their hashes are.
    QString code(Role r) const { return codes.value(r); }
    /// Hashing takes a moment on a slow computer, so it is done beside the interface.
    bool isMaking(Role r) const { return making.contains(r); }
    void newCode(Role r);
    void setPassword(const QString &password, Role r) { setSecret(r, password, false); }
    /// Also signs out everyone who came in with it.
    void turnOff(Role r);

    const FirewallState &firewallState() const { return wall; }
    /// Asks Windows again, beside the interface.
    void lookAtFirewall();
    /// Everything waiting is written, and nobody is listened to any more.
    void finish();

    // For the views. A command is handed around as a value that only C++ looks into; nothing chosen is `undefined`.
    Q_INVOKABLE QString title(const QVariant &command) const;
    Q_INVOKABLE static QString symbol(const QVariant &command);
    Q_INVOKABLE static void copy(const QString &text);
signals:
    void settingsChanged();
    void serverChanged();
    void socketsChanged();
    void placesChanged();
    void accessChanged();
    void oscProblemChanged();
    void firewallChanged();
private:
    void connectAll();
    void apply(const AutomationSettings &old);
    void startServer();
    void setState(const NetworkServer::State &s);
    void setSecret(Role r, const QString &word, bool isCode);
    void keepAwake();
    NetworkServer::State state;
    QHash<QUuid, int> open;
    QList<NetworkPlace> known;
    std::unique_ptr<NetworkWatch> watch;
    QHash<Role, QString> codes;
    QSet<Role> making;
    QHash<Role, int> turn;
    QString oscProblem;
    FirewallState wall;
    std::shared_ptr<void> awake;
    bool isMissing = false;
};

/// The value QML hands around, and back.
QVariant commandValue(const std::optional<Command> &c);
std::optional<Command> commandOf(const QVariant &v);

} // namespace amvon
