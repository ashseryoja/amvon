#pragma once
#include <QStringList>

class QMimeData;

/// What this module asks of the system itself.
namespace amvon::desk {
/// The sound for "that is not possible now". Silent with AMVON_SILENT and in tests.
void beep();
/// How many there were: for tests.
int beeps();
/// Opens the folder of these files in File Explorer and selects them.
void reveal(const QStringList &paths);
/// What was cut or copied. Tests have a clipboard of their own: the one of the system belongs to the user.
const QMimeData *copied();
void copy(QMimeData *data);
void useOwnClipboard();
namespace system { void beep(); void reveal(const QStringList &paths); }
} // namespace amvon::desk
