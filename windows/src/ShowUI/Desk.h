#pragma once
#include <QStringList>

/// The two things this module asks of the system itself.
namespace amvon::desk {
/// The sound for "that is not possible now". Silent with AMVON_SILENT and in tests.
void beep();
/// How many there were: for tests.
int beeps();
/// Opens the folder of these files in File Explorer and selects them.
void reveal(const QStringList &paths);
namespace system { void beep(); void reveal(const QStringList &paths); }
} // namespace amvon::desk
