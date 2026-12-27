#pragma once
#include <QString>
class QQuickWindow;

/// What the app asks of the system besides Qt. On a Mac, where the app only runs for development, these do little or nothing.
namespace amvon::platform {

/// Before the application object exists: the app's identity for the taskbar, a mark by which the installer sees that it runs.
void prepare();
/// Keeps what goes wrong in `folder` on this computer: `Log.txt` and, if the program crashes, a small file that shows where. Asks Windows to start the program again after a crash.
void keepProblems(const QString &folder);
/// A dark frame without a line of the system's accent colour around it.
void dress(QQuickWindow *w);
/// Gives a window our own bar instead of the system's title. Before it is shown.
void frame(QQuickWindow *w);
/// The menu with Move, Size and Close that a right click on a title opens.
void systemMenu(QQuickWindow *w);
/// Brings a window to the front although another program is in front: for a second start that hands over its files.
void allowOthersToFront();

} // namespace amvon::platform
