#include "Auth.h"
#include <QCryptographicHash>
#include <QMutexLocker>
#include <QPasswordDigestor>
#include <QRandomGenerator>
#include <algorithm>
#include <cmath>

namespace amvon {

QByteArray base64Url(const QByteArray &d) { return d.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals); }

namespace {
QByteArray randomBytes(int n)
{
    QByteArray d(n, '\0');
    for (auto &c : d) c = char(QRandomGenerator::system()->bounded(256));
    return d;
}
QByteArray sha256(const QByteArray &d) { return QCryptographicHash::hash(d, QCryptographicHash::Sha256); }
}

StoredSecret::StoredSecret(const QString &password, bool isCode, int iterations) : salt(randomBytes(16)), iterations(iterations), isCode(isCode) { hash = derive(password); }

QByteArray StoredSecret::derive(const QString &password) const
{
    QString p = password;
    // Codes are read aloud and typed on phones, so case, spaces and dashes do not matter in them.
    if (isCode) { p = p.toUpper(); p.removeIf([](QChar c) { return !c.isLetterOrNumber(); }); }
    return QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256, p.toUtf8(), salt, qBound(1, iterations, 10000000), 32);
}
bool StoredSecret::matches(const QString &password) const { return constantTimeEqual(derive(password), hash); }

QString StoredSecret::newCode()
{
    static const QLatin1StringView set("ABCDEFGHJKMNPQRSTUVWXYZ23456789"); // without look-alikes
    QString c;
    for (int i = 0; i < 8; ++i) {
        if (i == 4) c += u'-';
        c += set[QRandomGenerator::system()->bounded(int(set.size()))];
    }
    return c;
}
bool constantTimeEqual(const QByteArray &a, const QByteArray &b)
{
    if (a.size() != b.size()) return false;
    quint8 r = 0;
    for (qsizetype i = 0; i < a.size(); ++i) r = quint8(r | (quint8(a[i]) ^ quint8(b[i])));
    return r == 0;
}

AccessRecord Auth::snapshot() const { const QMutexLocker l(&lock); return record; }
bool Auth::isReady() const { const QMutexLocker l(&lock); return record.control.has_value(); }

void Auth::set(const std::optional<StoredSecret> &s, Role role)
{
    const auto r = [&] { const QMutexLocker l(&lock); (role == Role::Control ? record.control : record.view) = s; return record; }();
    if (changed) changed(r);
}

Auth::Login Auth::login(const QString &password, const QString &name, const QString &client)
{
    const double t = now();
    std::optional<StoredSecret> control, view;
    {
        const QMutexLocker l(&lock);
        const double until = std::max(failures.value(client).until, global.until);
        if (until > t) return Denied{Refusal::Wait, int(std::ceil(until - t))};
        // Count the attempt before checking it, so parallel guesses cannot slip past the limit.
        fail(client, t);
        control = record.control;
        view = record.view;
    }
    if (!control && !view) return Denied{Refusal::NotSet, 0};
    // Both are always checked, so timing does not tell which one exists or matched.
    const bool isControl = control && control->matches(password), isView = view && view->matches(password);
    if (!isControl && !isView) return Denied{Refusal::Wrong, 0};
    {
        const QMutexLocker l(&lock);
        failures.remove(client);
        global.count = std::max(0, global.count - 1);
    }
    return issue(isControl ? Role::Control : Role::View, name);
}
void Auth::fail(const QString &client, double t)
{
    const auto count = [t](Failures &f, int free) {
        if (t - f.last > 900) f.count = 0;
        f.count += 1;
        f.last = t;
        if (f.count >= free) f.until = t + std::min(900.0, 30 * std::pow(2.0, double(f.count - free)));
    };
    if (failures.size() > 500) failures.removeIf([t](const auto &i) { return t - i.value().last >= 900; });
    count(failures[client], freeAttempts);
    count(global, globalAttempts);
}
Auth::Entry Auth::issue(Role role, const QString &name)
{
    const QByteArray key = base64Url(randomBytes(32));
    PairedDevice d;
    d.name = name;
    d.name.removeIf([](QChar c) { return c == u'\n' || c == u'\r' || c == u'\x2028' || c == u'\x2029'; });
    d.name = d.name.left(60);
    d.role = role;
    d.keyHash = sha256(key);
    d.created = d.lastSeen = {now()};
    const auto r = [&] {
        const QMutexLocker l(&lock);
        record.devices.append(d);
        if (record.devices.size() > maxDevices) {
            std::sort(record.devices.begin(), record.devices.end(), [](const auto &a, const auto &b) { return a.lastSeen < b.lastSeen; });
            record.devices.remove(0, record.devices.size() - maxDevices);
        }
        return record;
    }();
    if (changed) changed(r);
    return {key, d};
}
std::optional<PairedDevice> Auth::device(const QByteArray &key)
{
    if (key.size() != 43) return std::nullopt;
    const auto h = sha256(key);
    const double t = now();
    std::optional<AccessRecord> save;
    std::optional<PairedDevice> found;
    {
        const QMutexLocker l(&lock);
        qsizetype hit = -1;
        for (qsizetype i = 0; i < record.devices.size(); ++i) if (constantTimeEqual(record.devices[i].keyHash, h)) hit = i;
        if (hit < 0 || t - record.devices[hit].lastSeen.seconds >= lifetime) return std::nullopt;
        if (t - record.devices[hit].lastSeen.seconds > 3600) { record.devices[hit].lastSeen = {t}; save = record; }
        found = record.devices[hit];
    }
    if (save && changed) changed(*save);
    return found;
}
void Auth::revoke(const QSet<QUuid> &ids)
{
    const auto r = [&] { const QMutexLocker l(&lock); record.devices.removeIf([&](const auto &d) { return ids.contains(d.id); }); return record; }();
    if (changed) changed(r);
    if (revoked) revoked(ids);
}
void Auth::use(const AccessRecord &r)
{
    QSet<QUuid> gone;
    {
        const QMutexLocker l(&lock);
        for (const auto &d : std::as_const(record.devices)) if (std::none_of(r.devices.begin(), r.devices.end(), [&](const auto &x) { return x.id == d.id; })) gone.insert(d.id);
        record = r;
    }
    if (revoked && !gone.isEmpty()) revoked(gone);
}

} // namespace amvon
