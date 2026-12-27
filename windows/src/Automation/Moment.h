#pragma once
#include "Core/DayTime.h"
#include "Core/Json.h"

namespace amvon {

/// A moment in seconds since 1970. In files it is counted from the beginning of 2001, as the Mac app writes it.
struct Moment {
    double seconds = 0;
    static constexpr double beginning = 978307200;
    static Moment now() { return {wallSeconds()}; }
    static Moment never() { return {-62135769600.0}; }
    QDateTime date() const { return QDateTime::fromMSecsSinceEpoch(qint64(std::floor(seconds * 1000 + 0.5))); }
    QJsonValue toJson() const { return seconds - beginning; }
    bool fromJson(const QJsonValue &j) { seconds = j.toDouble() + beginning; return j.isDouble(); }
    auto operator<=>(const Moment &) const = default;
};

} // namespace amvon
