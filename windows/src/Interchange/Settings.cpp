#include "Settings.h"

namespace amvon {

QString title(InterchangeSettings::Schedule s)
{
    using S = InterchangeSettings::Schedule;
    return s == S::Off ? QStringLiteral("Off") : s == S::Hourly ? QStringLiteral("Hourly") : s == S::Daily ? QStringLiteral("Daily") : QStringLiteral("Weekly");
}
double interval(InterchangeSettings::Schedule s)
{
    using S = InterchangeSettings::Schedule;
    return s == S::Off ? 0 : s == S::Hourly ? 3600 : s == S::Daily ? 86400 : 604800;
}

} // namespace amvon
