#pragma once
#include "Automation/AutomationModel.h"
#include "Core/RowList.h"

namespace amvon {

/// One line that says what something is doing, and the step that helps when it does not work.
struct StateWords {
    QString tone = QStringLiteral("off"), text, action;
    QVariantMap map() const { return {{QStringLiteral("tone"), tone}, {QStringLiteral("text"), text}, {QStringLiteral("action"), action}}; }
    bool operator==(const StateWords &) const = default;
};
/// What to say about the firewall of Windows. Nothing while it lets everybody through, or where there is none.
StateWords firewallWords(const FirewallState &s, bool isListening, bool isLocal);
/// Networks to choose from, plus the chosen one when it is not connected: [{value, title}].
QVariantList placeChoices(const QList<NetworkPlace> &places, const QString &chosen);

class NetworkPage : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool isOn READ isOn WRITE setOn NOTIFY changed)
    Q_PROPERTY(QString place READ place WRITE setPlace NOTIFY changed)
    Q_PROPERTY(QVariantList places READ places NOTIFY changed)
    Q_PROPERTY(int port READ port WRITE setPort NOTIFY changed)
    Q_PROPERTY(QVariantMap state READ state NOTIFY changed)
    Q_PROPERTY(QVariantMap wall READ wall NOTIFY changed)
    Q_PROPERTY(bool isRunning READ isRunning NOTIFY changed)
    Q_PROPERTY(QStringList addresses READ addresses NOTIFY changed)
    /// {state, code, isSet, isMaking} of each of the two ways in.
    Q_PROPERTY(QVariantMap control READ control NOTIFY changed)
    Q_PROPERTY(QVariantMap view READ view NOTIFY changed)
    Q_PROPERTY(amvon::RowList *devices READ deviceRows CONSTANT)
public:
    explicit NetworkPage(QObject *parent = nullptr);
    bool isOn() const { return model->settings().network.isOn; }
    void setOn(bool v) { model->change([&](auto &s) { s.network.isOn = v; }); }
    QString place() const { return model->settings().network.place; }
    void setPlace(const QString &v) { model->change([&](auto &s) { s.network.place = v; }); }
    QVariantList places() const;
    int port() const { return model->settings().network.port; }
    void setPort(int v) { model->change([&](auto &s) { s.network.port = v; }); }
    QVariantMap state() const;
    QVariantMap wall() const;
    bool isRunning() const { return model->serverState().kind == NetworkServer::State::Kind::Running; }
    QStringList addresses() const { return model->addresses(); }
    QVariantMap control() const { return access(Role::Control); }
    QVariantMap view() const { return access(Role::View); }
    RowList *deviceRows() { return &devices; }
    /// `role`: "control" or "view".
    Q_INVOKABLE void newCode(const QString &role) { model->newCode(role == u"view" ? Role::View : Role::Control); }
    /// False when it is too short or too long.
    Q_INVOKABLE bool setPassword(const QString &role, const QString &password);
    Q_INVOKABLE void turnOff(const QString &role) { model->turnOff(role == u"view" ? Role::View : Role::Control); }
    Q_INVOKABLE void forget(const QString &id) { model->auth.revoke({QUuid(id)}); }
    Q_INVOKABLE void forgetAll();
    Q_INVOKABLE static void helpWithFirewall(const QString &action);
signals:
    void changed();
private:
    QVariantMap access(Role r) const;
    void update();
    AutomationModel *model;
    RowList devices{{"name", "detail", "isHere"}};
};

class MidiPage : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool isOn READ isOn WRITE setOn NOTIFY changed)
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
    /// [{name, on}]
    Q_PROPERTY(QVariantList inputs READ inputs NOTIFY changed)
    Q_PROPERTY(QVariantList outputs READ outputs NOTIFY changed)
    Q_PROPERTY(QString last READ last NOTIFY lastChanged)
    Q_PROPERTY(bool hasOwnPort READ hasOwnPort NOTIFY changed)
    Q_PROPERTY(amvon::RowList *lines READ lineRows CONSTANT)
    Q_PROPERTY(amvon::UndoHub *undo READ undo CONSTANT)
    /// The line that takes the next key from the device.
    Q_PROPERTY(QString learning READ learningLine NOTIFY learningChanged)
public:
    explicit MidiPage(QObject *parent = nullptr);
    ~MidiPage() override;
    bool isOn() const { return model->settings().midi.isOn; }
    void setOn(bool v) { model->change([&](auto &s) { s.midi.isOn = v; }); }
    QString problem() const { return model->midi.problem(); }
    QVariantList inputs() const;
    QVariantList outputs() const;
    QString last() const { return model->midi.lastReceived().isEmpty() ? QString() : model->midi.lastReceived() + QStringLiteral(", from ") + model->midi.lastDevice(); }
    bool hasOwnPort() const { return model->midi.hasOwnPort(); }
    RowList *lineRows() { return &lines; }
    UndoHub *undo() const { return &model->midiUndo; }
    const QString &learningLine() const { return learning; }
    Q_INVOKABLE void listenTo(const QString &device, bool on);
    Q_INVOKABLE void sendTo(const QString &device, bool on);
    Q_INVOKABLE void add();
    Q_INVOKABLE void remove(const QString &id);
    /// `what`: isOn, kind, number, channel (0: any), device ("": any), command.
    Q_INVOKABLE void set(const QString &id, const QString &what, const QVariant &value);
    /// The next key or button from a device fills this line in. Once more: never mind.
    Q_INVOKABLE void learn(const QString &id);
signals:
    void changed();
    void lastChanged();
    void learningChanged();
private:
    void update();
    void edit(const QString &id, const std::function<void(MidiMapping &)> &f, const QString &what = {});
    AutomationModel *model;
    RowList lines{{"isOn", "kind", "number", "channel", "note", "device", "command"}};
    QString learning;
};

class OscPage : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool isOn READ isOn WRITE setOn NOTIFY changed)
    Q_PROPERTY(QString place READ place WRITE setPlace NOTIFY changed)
    Q_PROPERTY(QVariantList places READ places NOTIFY changed)
    Q_PROPERTY(int port READ port WRITE setPort NOTIFY changed)
    Q_PROPERTY(QVariantMap state READ state NOTIFY changed)
    Q_PROPERTY(QVariantMap wall READ wall NOTIFY changed)
    Q_PROPERTY(QString last READ last NOTIFY lastChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY lastChanged)
    Q_PROPERTY(QStringList allowed READ allowed NOTIFY changed)
    /// [{address, what}]
    Q_PROPERTY(QVariantList examples READ examples CONSTANT)
public:
    explicit OscPage(QObject *parent = nullptr);
    bool isOn() const { return model->settings().osc.isOn; }
    void setOn(bool v) { model->change([&](auto &s) { s.osc.isOn = v; }); }
    QString place() const { return model->settings().osc.interface_; }
    void setPlace(const QString &v) { model->change([&](auto &s) { s.osc.interface_ = v; }); }
    QVariantList places() const { return placeChoices(model->places(), place()); }
    int port() const { return model->settings().osc.port; }
    void setPort(int v) { model->change([&](auto &s) { s.osc.port = v; }); }
    QVariantMap state() const;
    QVariantMap wall() const;
    QString last() const { return model->osc.last(); }
    QString problem() const { return model->lastOscProblem(); }
    QStringList allowed() const { return model->settings().osc.allowed; }
    static QVariantList examples();
    Q_INVOKABLE static bool isAddress(const QString &text);
    /// False when it is no address.
    Q_INVOKABLE bool allow(const QString &address);
    Q_INVOKABLE void disallow(const QString &address) { model->change([&](auto &s) { s.osc.allowed.removeAll(address); }); }
    Q_INVOKABLE static void helpWithFirewall(const QString &action) { NetworkPage::helpWithFirewall(action); }
signals:
    void changed();
    void lastChanged();
private:
    AutomationModel *model;
};

class TimecodePage : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString time READ time NOTIFY timeChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(bool isOn READ isOn NOTIFY changed)
    Q_PROPERTY(bool isLocked READ isLocked NOTIFY changed)
    Q_PROPERTY(QVariantMap state READ state NOTIFY changed)
    /// "file", "input" or "midi".
    Q_PROPERTY(QString source READ source WRITE setSource NOTIFY changed)
    Q_PROPERTY(QString file READ file NOTIFY changed)
    Q_PROPERTY(QString device READ device WRITE setDevice NOTIFY changed)
    Q_PROPERTY(QVariantList devices READ devices NOTIFY devicesChanged)
    Q_PROPERTY(int channel READ channel WRITE setChannel NOTIFY changed)
    Q_PROPERTY(QString rate READ rate WRITE setRate NOTIFY changed)
    Q_PROPERTY(QVariantList rates READ rates CONSTANT)
    Q_PROPERTY(bool isFollowed READ isFollowed WRITE setFollowed NOTIFY changed)
    Q_PROPERTY(bool midiIsOn READ midiIsOn NOTIFY changed)
    Q_PROPERTY(amvon::RowList *timelines READ timelineRows CONSTANT)
public:
    explicit TimecodePage(QObject *parent = nullptr);
    QString time() const { const auto &t = service().current(); return t ? t->text() : QString(); }
    double progress() const { return std::clamp(service().progress(), 0.0, 1.0); }
    bool isOn() const { return service().isOn(); }
    bool isLocked() const { return service().state() == TimecodeService::State::Locked; }
    QVariantMap state() const;
    QString source() const;
    void setSource(const QString &v);
    QString file() const;
    QString device() const { return service().settings().device.value_or(QString()); }
    void setDevice(const QString &v) { edit([&](auto &s) { s.device = v.isEmpty() ? std::nullopt : std::optional(v); }); }
    QVariantList devices() const { return inputs; }
    int channel() const { return service().settings().channel; }
    void setChannel(int v) { edit([&](auto &s) { s.channel = v; }); }
    QString rate() const;
    void setRate(const QString &v);
    static QVariantList rates();
    bool isFollowed() const { return service().settings().isFollowed; }
    void setFollowed(bool v) { edit([&](auto &s) { s.isFollowed = v; }); }
    bool midiIsOn() const { return model->settings().midi.isOn; }
    RowList *timelineRows() { return &timelines; }
    Q_INVOKABLE void toggle() { if (isOn()) model->timecode.stop(); else model->timecode.start(); }
    Q_INVOKABLE void choose(const QUrl &file) { edit([&](auto &s) { s.file = file.toLocalFile(); }); }
    Q_INVOKABLE void turnOnMidi() { model->change([](auto &s) { s.midi.isOn = true; }); }
signals:
    void changed();
    void timeChanged();
    void progressChanged();
    void devicesChanged();
private:
    const TimecodeService &service() const { return model->timecode; }
    void edit(const std::function<void(TimecodeSettings &)> &f) { auto s = service().settings(); f(s); model->timecode.setSettings(s); }
    void update();
    AutomationModel *model;
    QVariantList inputs;
    RowList timelines{{"name", "range", "isPlaying"}};
};

} // namespace amvon
