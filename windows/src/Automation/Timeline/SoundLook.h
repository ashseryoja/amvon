#pragma once
#include <QList>
#include <QObject>
#include <functional>
#include <memory>
#include <optional>

namespace amvon {

/// What a sound file looks like: its length and how loud each part of it is.
struct SoundLook {
    double seconds = 0;
    /// The loudest sample in each of equal parts, scaled so the loudest part is 1.
    QList<float> peaks;
    static QList<float> fold(const QList<float> &fine, qsizetype count);
    /// Reads the file on a thread of its own. `done` comes on the thread of `home`, with nothing when it cannot be read as sound, unless the returned object is gone by then.
    static std::shared_ptr<void> read(const QString &path, QObject *home, std::function<void(const std::optional<SoundLook> &)> done);
};

} // namespace amvon
