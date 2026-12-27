#pragma once
#include "Core/Models.h"

namespace amvon {

/// How this workspace shows and drives slides. Saved with the workspace, so another one can differ: Settings/show.json, the same file as on the Mac.
struct ShowOptions {
    enum class Style { Grid, List, Text };
    static constexpr double smallest = 120, biggest = 520;
    Style style = Style::Grid;
    double size = 210;
    /// Draw thumbnails in the theme the current Look gives the previewed screen. Off: slides are shown as they are in the file.
    bool usesTheme = false;
    bool showsMedia = true;
    /// False: a click only selects, a double-click shows.
    bool clickShows = true;
    /// After the last slide, go on with the next playlist entry.
    bool continuesPlaylist = true;
    /// Edits to the slide on air reach the outputs at once.
    bool updatesLive = true;
    ProSize slideSize;
    Transition transition;
    std::optional<QUuid> previewScreen;
    double sourcesHeight = 270;
    QJsonValue toJson() const;
    /// Whatever cannot be read keeps its default, so one odd value never loses the others.
    bool fromJson(const QJsonValue &j);
    bool operator==(const ShowOptions &) const = default;
};
/// "Dissolve, 0.3 s"
QString text(const Transition &t);
/// A number as people write it here: "0,3" or "0.3", without needless noughts.
QString number(double v, int decimals = 2);

} // namespace amvon

AMVON_NAMES(amvon::ShowOptions::Style, {ShowOptions::Style::Grid, "grid"}, {ShowOptions::Style::List, "list"}, {ShowOptions::Style::Text, "text"})
