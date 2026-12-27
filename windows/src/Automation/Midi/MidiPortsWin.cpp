#include "MidiPorts.h"
#include <QHash>
#include <QTimer>
#include <algorithm>
#include <array>
#include <atomic>
#include <memory>
#include <vector>
#include <windows.h>
#include <mmsystem.h>
#include <cfgmgr32.h>

namespace amvon {

namespace {

// KSCATEGORY_AUDIO: every MIDI and sound device is announced under it.
constexpr GUID audioDevices = {0x6994AD04, 0x93EF, 0x11D0, {0xA3, 0xCC, 0x00, 0xA0, 0xC9, 0x22, 0x31, 0x96}};

QString why(const QString &name, MMRESULT r)
{
    if (r == MMSYSERR_ALLOCATED) return QStringLiteral("“%1” is used by another program. Windows lets most MIDI devices serve only one at a time.").arg(name);
    return QStringLiteral("“%1” could not be opened (code %2).").arg(name).arg(r);
}
/// Several devices may have one name; they are told apart by their order.
QList<MidiPorts::Device> named(const QStringList &names)
{
    QList<MidiPorts::Device> r;
    QHash<QString, int> seen;
    for (const auto &n : names) r.append({n + u'#' + QString::number(seen[n]++), n});
    return r;
}

/// One input, open.
class Input {
public:
    Input(QObject *home, const std::function<void(const MidiMessage &, const QString &)> *received, const QString &name) : home(home), received(received), name(name) {}
    ~Input()
    {
        if (!handle) return;
        closing = true;
        midiInStop(handle);
        midiInReset(handle); // gives the buffers back
        for (auto &h : headers) midiInUnprepareHeader(handle, &h, sizeof h);
        midiInClose(handle);
    }
    MMRESULT open(UINT index)
    {
        const MMRESULT r = midiInOpen(&handle, index, reinterpret_cast<DWORD_PTR>(&Input::arrived), reinterpret_cast<DWORD_PTR>(this), CALLBACK_FUNCTION);
        if (r != MMSYSERR_NOERROR) { handle = nullptr; return r; }
        for (size_t i = 0; i < headers.size(); ++i) {
            headers[i] = {};
            headers[i].lpData = buffers[i].data();
            headers[i].dwBufferLength = DWORD(buffers[i].size());
            midiInPrepareHeader(handle, &headers[i], sizeof(MIDIHDR));
            midiInAddBuffer(handle, &headers[i], sizeof(MIDIHDR));
        }
        return midiInStart(handle);
    }
private:
    /// On a thread of the driver, where no MIDI function may be called.
    static void CALLBACK arrived(HMIDIIN, UINT what, DWORD_PTR me, DWORD_PTR one, DWORD_PTR)
    {
        auto *self = reinterpret_cast<Input *>(me);
        if (what == MIM_DATA) {
            const quint32 v = quint32(one);
            const int s = v & 0xff, n = s >= 0xf0 ? (s == 0xf1 || s == 0xf3 ? 2 : s == 0xf2 ? 3 : 1) : (s >= 0xc0 && s <= 0xdf) ? 2 : 3;
            QByteArray b;
            for (int i = 0; i < n; ++i) b.append(char((v >> (8 * i)) & 0xff));
            self->give(b);
        } else if (what == MIM_LONGDATA || what == MIM_LONGERROR) {
            auto *h = reinterpret_cast<MIDIHDR *>(one);
            if (self->closing) return;
            if (what == MIM_LONGDATA && h->dwBytesRecorded > 0) self->give(QByteArray(h->lpData, qsizetype(h->dwBytesRecorded)));
            // The buffer goes back from the main thread. By then the input may be closed: `alive` tells.
            QMetaObject::invokeMethod(self->home, [self, h, alive = std::weak_ptr<int>(self->alive)] { if (alive.lock()) { h->dwBytesRecorded = 0; midiInAddBuffer(self->handle, h, sizeof(MIDIHDR)); } }, Qt::QueuedConnection);
        }
    }
    void give(const QByteArray &bytes)
    {
        const auto all = stream.read(bytes);
        if (all.isEmpty()) return;
        QMetaObject::invokeMethod(home, [f = received, all, name = name, alive = std::weak_ptr<int>(alive)] { if (alive.lock()) for (const auto &m : all) (*f)(m, name); }, Qt::QueuedConnection);
    }
    QObject *home;
    const std::function<void(const MidiMessage &, const QString &)> *received;
    QString name;
    HMIDIIN handle = nullptr;
    MidiStream stream; ///< used on the driver's thread only
    std::atomic<bool> closing = false;
    std::shared_ptr<int> alive = std::make_shared<int>(0);
    std::array<MIDIHDR, 4> headers{};
    std::array<std::array<char, 1024>, 4> buffers{};
};

/// One output, open.
class Output {
public:
    ~Output()
    {
        if (!handle) return;
        midiOutReset(handle);
        tidy(true);
        midiOutClose(handle);
    }
    MMRESULT open(UINT index)
    {
        const MMRESULT r = midiOutOpen(&handle, index, 0, 0, CALLBACK_NULL);
        if (r != MMSYSERR_NOERROR) handle = nullptr;
        return r;
    }
    void send(const QByteArray &b)
    {
        tidy(false);
        if (b.size() <= 3) {
            DWORD v = 0;
            for (qsizetype i = 0; i < b.size(); ++i) v |= DWORD(quint8(b[i])) << (8 * i);
            midiOutShortMsg(handle, v);
            return;
        }
        auto l = std::make_unique<Long>();
        l->data = b;
        l->header.lpData = l->data.data();
        l->header.dwBufferLength = l->header.dwBytesRecorded = DWORD(l->data.size());
        if (midiOutPrepareHeader(handle, &l->header, sizeof(MIDIHDR)) != MMSYSERR_NOERROR) return;
        if (midiOutLongMsg(handle, &l->header, sizeof(MIDIHDR)) != MMSYSERR_NOERROR) { midiOutUnprepareHeader(handle, &l->header, sizeof(MIDIHDR)); return; }
        waiting.push_back(std::move(l));
    }
private:
    struct Long { MIDIHDR header{}; QByteArray data; };
    /// Lets go of long messages that have left.
    void tidy(bool all)
    {
        std::erase_if(waiting, [&](const auto &l) {
            if (!all && !(l->header.dwFlags & MHDR_DONE)) return false;
            midiOutUnprepareHeader(handle, &l->header, sizeof(MIDIHDR));
            return true;
        });
    }
    HMIDIOUT handle = nullptr;
    std::vector<std::unique_ptr<Long>> waiting;
};

class WinMidi : public QObject, public MidiPorts {
public:
    explicit WinMidi(const Listener &l) : listener(l)
    {
        // A device is announced a moment before it can be opened, and in several parts.
        later.setSingleShot(true);
        later.setInterval(700);
        connect(&later, &QTimer::timeout, this, [this] {
            // A device that was pulled out and put in again has the same name and a dead handle.
            ins.clear();
            outs.clear();
            listener.changed();
        });
        CM_NOTIFY_FILTER f{};
        f.cbSize = sizeof f;
        f.FilterType = CM_NOTIFY_FILTER_TYPE_DEVICEINTERFACE;
        f.u.DeviceInterface.ClassGuid = audioDevices;
        if (CM_Register_Notification(&f, this, &WinMidi::told, &notification) != CR_SUCCESS) notification = nullptr;
    }
    ~WinMidi() override
    {
        if (notification) CM_Unregister_Notification(notification); // waits for a call in progress
        ins.clear();
        outs.clear();
    }
    QList<Device> inputs() const override
    {
        QStringList names;
        for (UINT i = 0, n = midiInGetNumDevs(); i < n; ++i) { MIDIINCAPSW c{}; names.append(midiInGetDevCapsW(i, &c, sizeof c) == MMSYSERR_NOERROR ? QString::fromWCharArray(c.szPname) : QStringLiteral("MIDI device")); }
        return named(names);
    }
    QList<Device> outputs() const override
    {
        QStringList names;
        for (UINT i = 0, n = midiOutGetNumDevs(); i < n; ++i) { MIDIOUTCAPSW c{}; names.append(midiOutGetDevCapsW(i, &c, sizeof c) == MMSYSERR_NOERROR ? QString::fromWCharArray(c.szPname) : QStringLiteral("MIDI device")); }
        return named(names);
    }
    QStringList listen(const QList<Device> &devices) override
    {
        return keep(ins, devices, inputs(), [this](const QString &name) { return std::make_unique<Input>(this, &listener.received, name); });
    }
    QStringList openOutputs(const QList<Device> &devices) override
    {
        return keep(outs, devices, outputs(), [](const QString &) { return std::make_unique<Output>(); });
    }
    void send(const QByteArray &message) override { for (auto &[id, o] : outs) o->send(message); }
    bool hasOwnPort() const override { return false; }
private:
    template<class T, class Make> static QStringList keep(std::vector<std::pair<QString, std::unique_ptr<T>>> &open, const QList<Device> &wanted, const QList<Device> &there, Make make)
    {
        QStringList problems;
        std::erase_if(open, [&](const auto &o) { return std::none_of(wanted.begin(), wanted.end(), [&](const auto &d) { return d.id == o.first; }); });
        for (const auto &d : wanted) {
            if (std::any_of(open.begin(), open.end(), [&](const auto &o) { return o.first == d.id; })) continue;
            const auto index = there.indexOf(d);
            if (index < 0) continue;
            auto one = make(d.name);
            if (const auto r = one->open(UINT(index)); r != MMSYSERR_NOERROR) problems.append(why(d.name, r));
            else open.emplace_back(d.id, std::move(one));
        }
        return problems;
    }
    static DWORD CALLBACK told(HCMNOTIFICATION, PVOID me, CM_NOTIFY_ACTION, PCM_NOTIFY_EVENT_DATA, DWORD)
    {
        auto *self = static_cast<WinMidi *>(me);
        QMetaObject::invokeMethod(self, [self] { self->later.start(); }, Qt::QueuedConnection);
        return ERROR_SUCCESS;
    }
    Listener listener;
    QTimer later;
    HCMNOTIFICATION notification = nullptr;
    std::vector<std::pair<QString, std::unique_ptr<Input>>> ins;
    std::vector<std::pair<QString, std::unique_ptr<Output>>> outs;
};

} // namespace

std::unique_ptr<MidiPorts> MidiPorts::open(const Listener &l, const QString &, QString *error)
{
    if (error) error->clear();
    return std::make_unique<WinMidi>(l);
}

} // namespace amvon
