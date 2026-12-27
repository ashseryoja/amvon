#pragma once
#include "Models.h"

// What a slide does besides being shown: its label, hot key, auto-advance and actions, stored in the fields ProPresenter uses.
// The accessors themselves are members of ProAction and ProCue.

namespace amvon {

class AppContext;
class Workspace;

/// A reference to something kept outside the presentation: identifier plus name, because either may be all that still matches.
struct ProReference {
    QString id, name;
    static ProReference from(const WireMessage &m);
    WireMessage raw() const;
    /// The entry with this identifier, otherwise the first one with this name.
    template<class T> const T *find(const QList<T> &list) const
    {
        for (const auto &x : list) { if constexpr (std::is_same_v<decltype(x.id), QString>) { if (sameID(x.id, id)) return &x; } else if (sameID(text(x.id), id)) return &x; }
        if (!name.isEmpty()) for (const auto &x : list) if (x.name == name) return &x;
        return nullptr;
    }
    bool operator==(const ProReference &) const = default;
};
struct ProLabel {
    QString text;
    std::optional<ProColor> color;
    bool operator==(const ProLabel &) const = default;
};
/// What happens by itself some time after a slide was shown.
struct ProAdvance {
    enum class Target { Next = 1, First = 4 };
    Target target = Target::Next;
    double seconds = 0;
    bool operator==(const ProAdvance &) const = default;
};
/// Physical keys as numbered in `.pro` files: 1…26 = A…Z, 27…36 = 0…9.
namespace ProKey {
std::optional<QString> name(int code);
std::optional<int> code(const QString &name);
}
/// Type names for drags and the clipboard. Files are dragged as plain file addresses.
namespace DragKind {
inline constexpr auto command = "application/x-amvon-command";     ///< JSON `Command`
inline constexpr auto mediaItem = "application/x-amvon-media-item"; ///< JSON `MediaItem`
inline constexpr auto slides = "application/x-amvon-slides";        ///< JSON `SlideClip` (Render)
}

namespace actions {
/// A stored transition counts when its effect is switched on. A cut is always stored as switched off, and counts too.
bool setsTransition(const std::optional<WireMessage> &record);
/// A song from another computer brings its timer along: the action stores what the timer counts, so it can be made here.
void addMissingTimer(const ProAction &a, Workspace &ws);
/// The commands this action stands for, in order. Empty when what it refers to does not exist here or has no counterpart.
QList<Command> commands(const ProAction &a, AppContext &context);
/// The action that makes a slide run `command`, or nothing when the format has no action for it.
std::optional<ProAction> action(const Command &c, const Workspace &ws);
/// Starts a picture, video or sound together with the slide.
ProAction startMedia(const MediaItem &item, const ProSize &size = {});
/// The file this action starts, with the settings it has on the slide; also when the file is not on this computer.
std::optional<MediaItem> mediaItem(const ProAction &a);
/// Fills in the settings `a` has on the slide.
void readMedia(const ProAction &a, MediaItem &item);
/// Stores the size and the end of `item` on the slide. Everything else about the media stays as it is.
void writeMediaChoices(ProAction &a, const MediaItem &item);
}

/// What becomes of an item at its end, as one choice. In the item it is a mode and two settings.
enum class MediaEnd { Loop, Hold, Clear, Next };
MediaEnd mediaEnd(const MediaItem &i);
/// `inList`: something can follow, as in a playlist of the bins. On a slide nothing does.
QList<MediaEnd> mediaEndChoices(MediaItem::Kind k, bool inList = true);
QString title(MediaEnd e, const MediaItem &i);
void apply(MediaEnd e, MediaItem &i);
QString title(MediaScaling s);

} // namespace amvon
