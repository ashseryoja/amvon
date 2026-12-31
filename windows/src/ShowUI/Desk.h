#pragma once
class QMimeData;

/// The clipboard for this module. Tests have one of their own: the one of the system belongs to the user.
namespace amvon::desk {
/// What was cut or copied.
const QMimeData *copied();
void copy(QMimeData *data);
void useOwnClipboard();
} // namespace amvon::desk
