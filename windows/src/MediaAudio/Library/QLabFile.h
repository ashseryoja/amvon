#pragma once
#include "Core/Models.h"
#include <QHash>
#include <variant>

namespace amvon {

/// Reads the sound of a QLab workspace brought over from a Mac: its groups become DJ playlists. The file itself is never changed.
/// It is a keyed archive. Its objects are looked at as plain data, so nothing stored in it is ever brought to life.
namespace qlab {
struct Playlist { QString name; DJRules rules; bool shuffles = false, repeats = false; QList<MediaItem> items; };
struct Result { QList<Playlist> playlists; QString error; };
/// The files a dialog offers.
inline QStringList endings() { return {QStringLiteral("qlab5"), QStringLiteral("qlab4")}; }
Result read(const QString &path);
}

/// A binary property list, read object by object.
class BinaryList {
public:
    struct None { bool operator==(const None &) const = default; };
    struct Link { int to = 0; bool operator==(const Link &) const = default; };
    using Map = QHash<QString, int>;
    using Value = std::variant<None, double, QString, QByteArray, Link, QList<int>, Map>;
    static std::shared_ptr<BinaryList> open(const QByteArray &d);
    int top = 0;
    /// Nothing when there is no such object.
    const Value *object(int ref) const;
private:
    std::optional<Value> read(int ref) const;
    std::optional<qint64> number(qint64 at, qint64 n) const;
    std::optional<QList<int>> refs(qint64 at, qint64 n) const;
    bool isText(int ref) const;
    uchar at(qint64 i) const { return uchar(bytes[i]); }
    QByteArray bytes;
    QList<qint64> offsets;
    int refSize = 0;
    mutable QHash<int, std::shared_ptr<std::optional<Value>>> known;
};

} // namespace amvon
