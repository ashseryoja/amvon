#pragma once
#include "OutputPlan.h"

namespace amvon {

/// A picture format offered for NDI signals.
struct SignalFormat {
    struct Rate { const char *title; int n, d; };
    QString title;
    double width = 1920, height = 1080;
    int rateN = 60, rateD = 1;
    ProSize size() const { return {width, height}; }
    bool operator==(const SignalFormat &) const = default;
    static const QList<Rate> &rates();
    static const QList<SignalFormat> &all();
    /// 1080p with 60 frames.
    static SignalFormat usual();
    static std::optional<SignalFormat> of(const ProSize &size, const NDISignal &s);
    /// "59.94"
    static QString rate(const NDISignal &s);
};

/// Where the picture of an output can go.
struct Destination {
    enum class Kind { Display, NDI, Window, Nowhere };
    Kind kind = Kind::Nowhere;
    DisplayInfo display;
    SignalFormat format;
    QString name;           ///< of the signal
    static Destination to(const DisplayInfo &d) { return {Kind::Display, d, {}, {}}; }
    static Destination ndi(const SignalFormat &f, const QString &name) { return {Kind::NDI, {}, f, name}; }
    static Destination window() { return {Kind::Window, {}, {}, {}}; }
    static Destination nowhere() { return {}; }
};

/// Which part of a display an output fills, for controllers that spread one signal over several walls.
enum class DisplayPart { Full, Halves, Quarters, Thirds, Own };
QString title(DisplayPart p);
/// Columns and rows.
QSize grid(DisplayPart p);
ProRect cell(DisplayPart p, int i);
struct FoundPart { DisplayPart part = DisplayPart::Own; int cell = 0; bool operator==(const FoundPart &) const = default; };
FoundPart partOf(const ProRect &frame);

/// "1920 × 1080"
QString text(const ProSize &s);

/// Gives an output its place. The screen takes the size of what it is shown on, so nothing is scaled on the way.
void send(ScreenSpec &s, int output, const Destination &d);
/// As large as the part of the display the output fills.
void fit(ScreenSpec &s, int output, const DisplayInfo &d);
/// "Projector", "NDI Amvon", "No output": where the picture of this output goes.
QString title(const OutputTarget &t, const QList<DisplayInfo> &displays);

} // namespace amvon
