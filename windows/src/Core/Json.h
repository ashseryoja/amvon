#pragma once
#include "ProFormat/Pro.h"
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QMap>
#include <QUuid>
#include <memory>

// Settings files are the same JSON the Mac app writes, so a workspace folder can move between the two.
// A type takes part by listing its fields once:
//     template<class V, class S> static void fields(V &v, S &s) { v("id", s.id); v("name", s.name); }
// An enum takes part through AMVON_NAMES. Missing fields keep their defaults; unknown names make reading fail.

namespace amvon {

/// Identifiers are written in upper case without braces, as Swift does.
inline QString text(const QUuid &id) { return id.toString(QUuid::WithoutBraces).toUpper(); }
/// Macros and slides already have one that is a text.
inline QString text(const QString &id) { return id; }

/// A value that is allowed to contain its own type. Copies like a plain value.
template<class T> class Boxed {
    std::shared_ptr<const T> p;
public:
    Boxed() = default;
    Boxed(const T &v) : p(std::make_shared<const T>(v)) {}
    explicit operator bool() const { return bool(p); }
    const T &operator*() const { return *p; }
    const T *operator->() const { return p.get(); }
    bool operator==(const Boxed &o) const { return p == o.p || (p && o.p && *p == *o.p); }
};

namespace json {

template<class E> struct Names; // static QList<std::pair<E, const char *>> list();
template<class E> QString name(E e) { for (const auto &[v, n] : Names<E>::list()) if (v == e) return QString::fromLatin1(n); return {}; }
template<class E> std::optional<E> named(const QString &s) { for (const auto &[v, n] : Names<E>::list()) if (s == QLatin1String(n)) return v; return std::nullopt; }

struct Writer;
struct Reader;
template<class T> struct Codec;
template<class T> QJsonValue write(const T &v) { return Codec<T>::write(v); }
template<class T> bool read(const QJsonValue &j, T &v) { return Codec<T>::read(j, v); }

template<class T> struct IsOptional : std::false_type {};
template<class T> struct IsOptional<std::optional<T>> : std::true_type {};
template<class T> struct IsOptional<Boxed<T>> : std::true_type {};

template<class T> concept WritesItself = requires(const T &t, T &m, const QJsonValue &j) { { t.toJson() } -> std::convertible_to<QJsonValue>; { m.fromJson(j) } -> std::same_as<bool>; };

/// While one of these lives, a file is read piece by piece: what another version of Amvon wrote differently gets its usual value, and only what makes no sense at all is left out of its list. `lost` counts both.
struct Careful {
    explicit Careful(int &lost) : before(counter) { counter = &lost; }
    ~Careful() { counter = before; }
    Careful(const Careful &) = delete;
    static bool forgives() { if (counter) ++*counter; return counter; }
    static bool isOn() { return counter; }
private:
    int *before;
    static inline thread_local int *counter = nullptr;
};

struct Writer {
    QJsonObject o;
    template<class T> void operator()(const char *key, const T &v)
    {
        if constexpr (IsOptional<T>::value) { if (v) o.insert(QLatin1String(key), json::write(*v)); }
        else o.insert(QLatin1String(key), json::write(v));
    }
};
struct Reader {
    QJsonObject o;
    bool ok = true;
    template<class T> void operator()(const char *key, T &v)
    {
        const auto i = o.constFind(QLatin1String(key));
        if (i == o.constEnd() || i->isNull()) return;
        if (!Careful::isOn()) { if (!json::read(*i, v)) ok = false; return; }
        T t = v;
        if (json::read(*i, t)) v = std::move(t);
        // Something with a meaning of its own, such as a command, must not turn into another one.
        else if (WritesItself<T>) ok = false;
        else Careful::forgives();
    }
};

template<class T> concept HasFields = requires(Writer w, const T &t) { T::fields(w, t); };
template<class T> concept HasNames = requires { Names<T>::list(); };

template<class T> struct Codec {
    static QJsonValue write(const T &v)
    {
        if constexpr (WritesItself<T>) return v.toJson();
        else if constexpr (HasFields<T>) { Writer w; T::fields(w, v); return w.o; }
        else if constexpr (HasNames<T>) return json::name(v);
        else static_assert(sizeof(T) == 0, "give this type fields(), toJson()/fromJson() or AMVON_NAMES");
    }
    static bool read(const QJsonValue &j, T &v)
    {
        if constexpr (WritesItself<T>) return v.fromJson(j);
        else if constexpr (HasFields<T>) { if (!j.isObject()) return false; Reader r{j.toObject()}; T::fields(r, v); return r.ok; }
        else { const auto e = json::named<T>(j.toString()); if (e) v = *e; return bool(e); }
    }
};
template<> struct Codec<bool> { static QJsonValue write(bool v) { return v; } static bool read(const QJsonValue &j, bool &v) { v = j.toBool(v); return j.isBool(); } };
template<> struct Codec<int> { static QJsonValue write(int v) { return v; } static bool read(const QJsonValue &j, int &v) { v = int(j.toDouble()); return j.isDouble(); } };
template<> struct Codec<quint32> { static QJsonValue write(quint32 v) { return qint64(v); } static bool read(const QJsonValue &j, quint32 &v) { v = quint32(j.toInteger()); return j.isDouble(); } };
template<> struct Codec<qint64> { static QJsonValue write(qint64 v) { return v; } static bool read(const QJsonValue &j, qint64 &v) { v = j.toInteger(); return j.isDouble(); } };
template<> struct Codec<double> { static QJsonValue write(double v) { return v; } static bool read(const QJsonValue &j, double &v) { v = j.toDouble(); return j.isDouble(); } };
template<> struct Codec<QString> { static QJsonValue write(const QString &v) { return v; } static bool read(const QJsonValue &j, QString &v) { v = j.toString(); return j.isString(); } };
template<> struct Codec<QUuid> { static QJsonValue write(const QUuid &v) { return text(v); } static bool read(const QJsonValue &j, QUuid &v) { v = QUuid::fromString(j.toString()); return !v.isNull(); } };
template<> struct Codec<QByteArray> { static QJsonValue write(const QByteArray &v) { return QString::fromLatin1(v.toBase64()); } static bool read(const QJsonValue &j, QByteArray &v) { v = QByteArray::fromBase64(j.toString().toLatin1()); return j.isString(); } };
template<class T> struct Codec<std::optional<T>> {
    static QJsonValue write(const std::optional<T> &v) { return v ? json::write(*v) : QJsonValue(); }
    static bool read(const QJsonValue &j, std::optional<T> &v) { if (j.isNull() || j.isUndefined()) { v.reset(); return true; } T t{}; if (!json::read(j, t)) return false; v = std::move(t); return true; }
};
template<class T> struct Codec<Boxed<T>> {
    static QJsonValue write(const Boxed<T> &v) { return v ? json::write(*v) : QJsonValue(); }
    static bool read(const QJsonValue &j, Boxed<T> &v) { T t{}; if (!json::read(j, t)) return false; v = Boxed<T>(t); return true; }
};
template<class T> struct Codec<QList<T>> {
    static QJsonValue write(const QList<T> &v) { QJsonArray a; for (const auto &x : v) a.append(json::write(x)); return a; }
    static bool read(const QJsonValue &j, QList<T> &v)
    {
        if (!j.isArray()) return false;
        QList<T> r;
        for (const auto &x : j.toArray()) { T t{}; if (json::read(QJsonValue(x), t)) r.append(std::move(t)); else if (!Careful::forgives()) return false; }
        v = std::move(r);
        return true;
    }
};
/// Swift writes dictionaries with words for keys as objects.
template<class T> struct Codec<QMap<QString, T>> {
    static QJsonValue write(const QMap<QString, T> &v) { QJsonObject o; for (auto i = v.begin(); i != v.end(); ++i) o.insert(i.key(), json::write(i.value())); return o; }
    static bool read(const QJsonValue &j, QMap<QString, T> &v)
    {
        if (!j.isObject()) return false;
        const auto o = j.toObject();
        QMap<QString, T> r;
        for (auto i = o.begin(); i != o.end(); ++i) { T t{}; if (json::read(QJsonValue(i.value()), t)) r.insert(i.key(), std::move(t)); else if (!Careful::forgives()) return false; }
        v = std::move(r);
        return true;
    }
};
template<> struct Codec<ProColor> {
    static QJsonValue write(const ProColor &c) { return QJsonObject{{"r", c.r}, {"g", c.g}, {"b", c.b}, {"a", c.a}}; }
    static bool read(const QJsonValue &j, ProColor &c) { c = {j["r"].toDouble(), j["g"].toDouble(), j["b"].toDouble(), j["a"].toDouble(1)}; return j.isObject(); }
};
template<> struct Codec<ProSize> {
    static QJsonValue write(const ProSize &c) { return QJsonObject{{"width", c.width}, {"height", c.height}}; }
    static bool read(const QJsonValue &j, ProSize &c) { c = {j["width"].toDouble(), j["height"].toDouble()}; return j.isObject(); }
};
template<> struct Codec<ProRect> {
    static QJsonValue write(const ProRect &c) { return QJsonObject{{"x", c.x}, {"y", c.y}, {"width", c.width}, {"height", c.height}}; }
    static bool read(const QJsonValue &j, ProRect &c) { c = {j["x"].toDouble(), j["y"].toDouble(), j["width"].toDouble(), j["height"].toDouble()}; return j.isObject(); }
};

/// The one case of a Swift enum with values: {"case": {…}}.
inline std::pair<QString, QJsonObject> theCase(const QJsonValue &j) { const auto o = j.toObject(); return o.isEmpty() ? std::pair<QString, QJsonObject>{} : std::pair{o.begin().key(), o.begin().value().toObject()}; }
inline QJsonObject makeCase(const char *name, const QJsonObject &values = {}) { return {{QLatin1String(name), values}}; }

} // namespace json
} // namespace amvon

/// AMVON_NAMES(MediaScaling, {MediaScaling::Fit, "fit"}, …), at namespace level inside `amvon::json`'s reach. Also gives the order a menu lists them in.
#define AMVON_NAMES(Type, ...) \
    template<> struct amvon::json::Names<Type> { static const QList<std::pair<Type, const char *>> &list() { static const QList<std::pair<Type, const char *>> l{__VA_ARGS__}; return l; } };
