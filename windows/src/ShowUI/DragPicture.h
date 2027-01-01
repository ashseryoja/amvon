#pragma once
#include "SlideInfo.h"
#include <QMimeData>
#include <QPixmap>
#include <QQuickItem>

/// What is seen under the pointer while something is dragged out of the slides or the sidebar.
namespace amvon::dragpicture {
/// Words on a dark pill, for what has no picture.
QPixmap label(const QString &words, QQuickItem *from);
/// The slide, with a second one behind it and a number when there are several.
QPixmap slide(const std::optional<ProSlide> &s, int several, QQuickItem *from);
} // namespace amvon::dragpicture
