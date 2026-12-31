#pragma once
#include "AppWindows.h"
#include "TrayIcon.h"
#include <QElapsedTimer>

namespace amvon {

/// The icon beside the clock and the small window it opens: what is on the screen, what plays, and the buttons for both, over any other program.
/// Modules put their part into the slot `tray`. `UIRegistry::showsTray` switches it off.
class Tray : public QObject {
    Q_OBJECT
public:
    Tray(AppContext *c, Windows *w, QObject *parent = nullptr);
    void toggle();
private slots:
    void place();
private:
    void update();
    AppContext *context;
    Windows *windows;
    std::unique_ptr<platform::TrayIcon> icon;
    QPointer<QQuickWindow> panel;
    QElapsedTimer closed;
};

} // namespace amvon
