#pragma once
#include "Core/Models.h"
#include "ProFormat/Pro.h"
#include <QHash>
#include <QSet>

namespace amvon {

/// Result of converting one settings file: what we understood, and in plain words what we did not.
template<class T> struct Converted { QList<T> items; QStringList notes; };

/// Reads ProPresenter's settings files. Field numbers were checked on a real workspace of version 21.4;
/// parts that no real file contained follow the published schema named in SPEC.md 10a and are marked “by schema”.
/// Everything throws `Failure` when the bytes are damaged.
namespace propresenter {

Converted<NamedColor> groups(const QByteArray &d);
Converted<NamedColor> labels(const QByteArray &d);
Converted<TimerSpec> timers(const QByteArray &d);
Converted<PropSpec> props(const QByteArray &d);
Converted<MaskSpec> masks(const WireMessage &workspace);
Converted<StageLayoutSpec> stageLayouts(const QByteArray &d);
Converted<ClearGroupSpec> clearGroups(const QByteArray &d);

using MediaOf = std::function<std::optional<MediaItem>(const ProAction &)>;
Converted<MacroSpec> macros(const QByteArray &d, const MediaOf &media);

struct Screens { QList<ScreenSpec> screens; QList<LookSpec> looks; std::optional<QUuid> liveLook; QStringList notes; };
/// `theme` turns the stored path and slide identifier of a theme into a reference to our copy.
Screens screens(const WireMessage &workspace, const std::function<std::optional<ThemeReference>(const QString &path, const QString &slide)> &theme);
/// The name of a theme in such a path: what follows “Themes”.
QString themeName(const QString &path);

/// Order and folders are kept; `folder` joins nested folder names with “/”. Paths are those stored in the file.
Converted<Playlist> playlists(const QByteArray &d);
Converted<MediaPlaylist> mediaPlaylists(const QByteArray &d, bool audio);
std::optional<MediaItem> mediaItem(const ProAction &a, const std::optional<QString> &name = {});

/// Macros that slides call: every identifier in capitals with the names stored next to it and how often.
using MacroUses = QHash<QString, QHash<QString, int>>;
void macroUses(const ProPresentation &p, MacroUses &uses);

QString uuidText(const std::optional<WireMessage> &m);
}

} // namespace amvon
