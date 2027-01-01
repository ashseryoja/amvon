#pragma once
#include "Desktop.h"
#include "Models.h"

/// What files are, for every module: the lists of endings are here and nowhere else.
namespace amvon::mediafiles {

/// By its ending, without opening it. Nothing: neither picture, video nor sound.
std::optional<MediaItem::Kind> kind(const QString &path);
/// A file as it is taken into a list or a slide. Sound plays once, pictures and videos stay.
std::optional<MediaItem> item(const QString &path);
/// Seconds into a video where it begins, when its start is cut off.
double start(const ProMedia &m);
using Kinds = QList<MediaItem::Kind>;
/// The endings without the point, for a dialog that opens files.
QStringList endings(const Kinds &kinds);
/// "Pictures", "Pictures and videos".
QString names(const Kinds &kinds);
/// For `desktop::choose`: these files first, then all.
desktop::Choice choice(const QString &title, const QString &button, const Kinds &kinds, bool many = false);
inline const Kinds seen{MediaItem::Kind::Image, MediaItem::Kind::Video}, all{MediaItem::Kind::Image, MediaItem::Kind::Video, MediaItem::Kind::Audio};

} // namespace amvon::mediafiles
