#pragma once
#include "Core/Models.h"
#include "Lyrics.h"
#include "Render/SlideRenderer.h"

namespace amvon {

class Workspace;

/// Turns text and pictures into presentations. Everything imported goes through here, so all of it opens in any program that reads `.pro`.
class DeckBuilder {
public:
    ProSize size{1920, 1080};
    std::optional<ProSlide> theme;
    QList<NamedColor> groups;
    /// PostScript name. A font both systems come with, so slides made here look the same there.
    QString font = QStringLiteral("Arial-BoldMT");
    double fontSize = 90;
    /// Long words get smaller until they fit the style.
    bool fits = false;

    explicit DeckBuilder(const std::optional<ProSlide> &theme = {}, const QList<NamedColor> &groups = {});
    /// A look for Bible verses. It takes the place of the style.
    void setLook(const std::optional<ProSlide> &l) { look = l; if (l) size = l->size(); }

    struct Box {
        QString name, text;
        ProRect frame;
        double fontSize = 90;
        ProElement::Alignment alignment = ProElement::Alignment::Center;
        ProElement::VerticalAlignment vertical = ProElement::VerticalAlignment::Middle;
    };
    using Named = std::pair<QString, QString>; ///< name of the box, words
    /// Places for one, two or more texts, on a canvas of 1920 × 1080 stretched to the slide size.
    QList<Box> boxes(const QList<Named> &texts) const;
    ProElement element(const Box &b) const;
    ProCue cue(const QList<Box> &boxes, const QString &name = {}) const;
    /// A slide with these elements, in the look of the theme slide if there is one.
    ProCue cue(const QList<ProElement> &elements, const std::optional<ProColor> &background, const QString &name = {}, bool themed = true) const;
    ProElement picture(const QUrl &url, const ProSize &pixels, const QString &name = QStringLiteral("Picture"), bool fills = false, const std::optional<ProRect> &area = {}) const;

    struct Section { QString name; QList<ProCue> cues; };
    /// The workspace's own spelling and colour of a group. “Verse 7” borrows the colour of “Verse” or “Verse 1”.
    ProGroup group(const QString &name, const QList<ProCue> &cues) const;
    ProPresentation presentation(const QString &name, const QList<Section> &sections, const std::optional<QList<int>> &order = {}) const;
    ProPresentation presentation(const QString &name, const LyricDeck &deck) const;
private:
    std::optional<ProSlide> look;
};

/// Text of slides, without styling.
namespace plain {
QString text(const ProElement &e);
QString normal(const QString &s);
}

/// Writes a new presentation into a library of this workspace. An existing file is never replaced: the new one gets a number. For the main thread.
QString addPresentation(Workspace &ws, const ProPresentation &p, const QString &library);

} // namespace amvon
