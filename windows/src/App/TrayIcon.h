#pragma once
#include <QImage>
#include <QRect>
#include <functional>
#include <memory>

namespace amvon::platform {

/// An icon beside the clock, in the notification area of Windows. It stays when the taskbar starts anew or the scaling changes.
class TrayIcon {
public:
    struct Item { QString title; std::function<void()> action; };
    virtual ~TrayIcon() = default;
    /// Where it stands on the screen, in points. Empty: the system does not say.
    virtual QRect place() const = 0;
    /// Asks for the picture again.
    virtual void renew() = 0;

    /// Draws it for a size in pixels.
    std::function<QImage(int size)> picture;
    std::function<void()> clicked;
    /// What a right click offers. The first one is what a double-click would do.
    QList<Item> menu;
};
/// Nothing where the system has no such place. Set `picture`, then `renew`: it appears with its first picture.
std::unique_ptr<TrayIcon> makeTrayIcon(const QString &name);

} // namespace amvon::platform
