#include "Desk.h"

namespace amvon::desk {
static int count = 0;
static bool isQuiet() { static const bool quiet = qEnvironmentVariableIsSet("AMVON_SILENT"); return quiet; }
void beep() { ++count; if (!isQuiet()) system::beep(); }
int beeps() { return count; }
void reveal(const QStringList &paths) { if (!paths.isEmpty() && !isQuiet()) system::reveal(paths); }
} // namespace amvon::desk
