#pragma once
#include <QJsonObject>
#include <QString>
#include <optional>

namespace amvon::pagescript {

/// Runs in every frame of a page. Finds the main video, reports how it runs, and shows it alone. Frames speak with each other, so that the program only has to speak with the page itself.
const QString &source();
/// A call into the frame `frame`, or into all of them when that is empty. The answer comes as a message with the same `ticket`.
QString call(const QString &frame, const QString &name, const QJsonValue &value, int ticket);

/// How the main video of one frame runs.
struct Report {
    QString id;
    double area = 0, position = 0, duration = 0, volume = 1;
    bool isPaused = true, hasEnded = false, isAd = false, isLocked = false;
    /// The larger one counts, and one that runs before one that waits.
    double weight() const { return area * (isPaused ? 1 : 4); }
    /// Nothing when the frame has no video, or went away.
    static std::optional<Report> read(const QJsonObject &o);
};

} // namespace amvon::pagescript
