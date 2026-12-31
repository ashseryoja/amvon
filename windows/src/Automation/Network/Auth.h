#pragma once
#include "Automation/WallTime.h"
#include <QHash>
#include <QList>
#include <QMutex>
#include <QSet>
#include <functional>
#include <variant>

namespace amvon {

enum class Role { View, Control };

/// A password as it is kept on disk: salted and slow to guess, never the password itself.
struct StoredSecret {
    QByteArray salt, hash;
    int iterations = 210000;
    bool isCode = false;
    StoredSecret() = default;
    /// Slow on purpose.
    StoredSecret(const QString &password, bool isCode, int iterations = 210000);
    bool matches(const QString &password) const;
    /// Eight letters and digits without look-alikes: "ABCD-2345".
    static QString newCode();
    template<class V, class S> static void fields(V &v, S &s) { v("salt", s.salt); v("hash", s.hash); v("iterations", s.iterations); v("isCode", s.isCode); }
    bool operator==(const StoredSecret &) const = default;
private:
    QByteArray derive(const QString &password) const;
};
/// Takes the same time wherever the first difference is.
bool constantTimeEqual(const QByteArray &a, const QByteArray &b);

/// A phone, computer or controller that has signed in. Only a hash of its key is kept.
struct PairedDevice {
    QUuid id = QUuid::createUuid();
    QString name;
    Role role = Role::View;
    QByteArray keyHash;
    WallTime created, lastSeen;
    template<class V, class S> static void fields(V &v, S &s) { v("id", s.id); v("name", s.name); v("role", s.role); v("keyHash", s.keyHash); v("created", s.created); v("lastSeen", s.lastSeen); }
    bool operator==(const PairedDevice &) const = default;
};

/// What is saved about network access.
struct AccessRecord {
    std::optional<StoredSecret> control, view;
    QList<PairedDevice> devices;
    template<class V, class S> static void fields(V &v, S &s) { v("control", s.control); v("view", s.view); v("devices", s.devices); }
    bool operator==(const AccessRecord &) const = default;
};

/// Checks passwords and keys. Used from several threads, so everything is behind one lock.
class Auth {
public:
    enum class Refusal { Wrong, Wait, NotSet };
    struct Entry { QByteArray key; PairedDevice device; };
    struct Denied { Refusal why = Refusal::Wrong; int seconds = 0; };
    using Login = std::variant<Entry, Denied>;
    static constexpr double lifetime = 30 * 86400;
    static constexpr int freeAttempts = 5, globalAttempts = 60, maxDevices = 60;

    explicit Auth(const AccessRecord &r, std::function<double()> now = wallSeconds) : record(r), now(std::move(now)) {}
    /// Called on any thread after a change that has to be saved.
    std::function<void(const AccessRecord &)> changed;
    /// Called with the devices that lost access.
    std::function<void(const QSet<QUuid> &)> revoked;

    AccessRecord snapshot() const;
    bool isReady() const;
    void set(const std::optional<StoredSecret> &s, Role role);
    /// Takes over passwords and devices from a backup. Devices it does not know lose access.
    void use(const AccessRecord &r);
    /// Slow on purpose. Do not call it on the main thread or on the server's thread.
    Login login(const QString &password, const QString &name, const QString &client);
    /// Makes a key for a device. The key is returned once and cannot be read later.
    Entry issue(Role role, const QString &name);
    std::optional<PairedDevice> device(const QByteArray &key);
    void revoke(const QSet<QUuid> &ids);
private:
    struct Failures { int count = 0; double until = 0, last = 0; };
    void fail(const QString &client, double t); ///< with the lock held
    mutable QMutex lock;
    AccessRecord record;
    QHash<QString, Failures> failures;
    Failures global;
    std::function<double()> now;
};

QByteArray base64Url(const QByteArray &d);

} // namespace amvon

AMVON_NAMES(amvon::Role, {Role::View, "view"}, {Role::Control, "control"})
