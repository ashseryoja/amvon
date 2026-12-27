#pragma once
#include "Displays.h"
#include <QPointer>
#include <QTimer>

class QScreen;
class QWindow;

namespace amvon {

/// The displays of this computer.
class SystemDisplays : public Displays {
    Q_OBJECT
public:
    explicit SystemDisplays(QObject *parent = nullptr);
    QList<DisplayInfo> displays() const override;
private:
    void watch(QScreen *s);
    QTimer settle;
};

/// What only the system knows. On Windows by its own functions, elsewhere as far as Qt tells: there the app only runs for development.
namespace native {
struct Monitor { QPointer<QScreen> screen; DisplayInfo info; QRect pixels; ///< among all displays, as the system counts
};
QList<Monitor> monitors();
/// Pictures stay on: no screen saver, no sleep.
void keepAwake(bool on);
/// The part `t` of its monitor, for a window that covers it.
std::optional<Monitor> monitor(quint32 display);

/// Before a window is shown for the first time or again. `covers`: it fills a display, lies above everything and is no window for the user's eyes: not in the taskbar, not in Alt+Tab, without a frame or an opening movement.
void dress(QWindow *w, bool covers);
/// Exactly these pixels, above the taskbar.
void place(QWindow *w, const QRect &pixels);
/// The first picture is there: people may see the window now.
void reveal(QWindow *w);
/// Messages of the system for one of these windows. `place`: where it has to stay; `aspect`: the shape a plain window keeps.
bool message(QWindow *w, void *message, qintptr *result, const std::optional<QRect> &place, double aspect);
void takeKeys(QWindow *w);
}

} // namespace amvon
