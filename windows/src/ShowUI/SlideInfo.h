#pragma once
#include "Core/Feature.h"
#include "Render/SlideRenderer.h"
#include <memory>

namespace amvon {

/// What a cell needs to know about a slide, read once from the file model and kept until the slide changes.
struct SlideInfo {
    struct Badge { QString id, symbol, title; bool isEnabled = true; int kind = 0; };
    ProCue cue;
    QString key;                          ///< identifier in upper case
    std::optional<ProSlide> slide;
    size_t hash = 0;
    std::optional<ProLabel> label;
    QString hotKey;                       ///< empty: none
    bool isEnabled = true, hasTimer = false;
    QList<Badge> badges;
    std::optional<ProAdvance> advance;
    std::optional<Transition> transition;
    /// Picture or video started by the slide, shown behind its thumbnail.
    std::optional<ProMedia> backdrop;
    QList<ProMedia> media;
    /// The words are fitted into a style, as they are on the screen.
    bool fits = false;

    explicit SlideInfo(const ProCue &cue, bool fits = false);
    /// Symbol and wording for an action, as badges and menus show it.
    static std::pair<QString, QString> face(const ProAction &a);
};

/// One place in the running order. The same slide appears several times when an arrangement repeats its group.
struct SlideEntry {
    struct Group {
        QString id, name;
        std::optional<ProColor> color;
        QString key;                      ///< empty: none
        int occurrence = 0, count = 0;
        bool operator==(const Group &) const = default;
    };
    QString id;
    int position = 0;
    Group group;
    int indexInGroup = 0;
    std::shared_ptr<const SlideInfo> info;
    QString cueID() const { return info->cue.id(); }
    bool opensGroup() const { return indexInGroup == 0; }
    bool closesGroup() const { return indexInGroup == group.count - 1; }
    /// Its own key, or that of the group it opens.
    QString key() const { return !info->hotKey.isEmpty() ? info->hotKey : opensGroup() ? group.key : QString(); }
};

/// The theme slide a Look puts over the slides of one screen.
struct ThemeLook {
    ProSlide slide;
    size_t hash = 0;
    /// The look of Bible verses instead of a style.
    bool isScripture = false;
    ThemeLook() = default;
    explicit ThemeLook(const ProSlide &s, bool scripture = false) : slide(s), hash(qHash(s.raw.encoded()) + (scripture ? 1 : 0)), isScripture(scripture) {}
    bool operator==(const ThemeLook &o) const { return hash == o.hash && isScripture == o.isScripture && slide == o.slide; }
};

/// Slower facts about a slide, worked out in the background.
struct SlideFacts {
    QString text;
    bool overflows = false;
    QStringList missing;
    /// The slide as its thumbnail shows it, when that is not the slide as it is in the file: in a style, or over its background.
    std::optional<ProSlide> picture;
    bool operator==(const SlideFacts &) const = default;
};

namespace slidework {
/// Finds the file behind a media reference. Works on any thread.
using Finder = std::function<std::optional<QString>(const ProMedia &)>;
SlideFacts facts(const SlideInfo &info, const std::optional<ThemeLook> &theme, bool backdrop, const Finder &find);
/// True when the thumbnail has to wait for `SlideFacts::picture`.
bool needsPicture(const SlideInfo &info, const std::optional<ThemeLook> &theme, bool backdrop);
}

/// Media files as slides and playlists take them.
namespace mediafiles {
std::optional<MediaItem::Kind> kind(const QString &path);
std::optional<MediaItem> item(const QString &path);
/// Pixels of a picture or of a video's first frame, turned the right way.
std::optional<ProSize> size(const MediaItem &m);
/// For file dialogs: "Pictures, videos and sounds (*.png …)".
QStringList filters();
}

} // namespace amvon
