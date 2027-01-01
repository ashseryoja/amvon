#pragma once
#include "PlanFiles.h"

namespace amvon {

/// Goes through a playlist: which entry is open, which one was shown last, and what comes after it.
/// It does not know how a presentation is opened: whoever owns the runner does that and answers with the document.
class PlaylistRunner : public QObject {
    Q_OBJECT
public:
    struct Place { QUuid playlist, item; bool operator==(const Place &) const = default; };
    using Opener = std::function<PresentationDocument *(const QString &path, const Place &at, const std::optional<QString> &arrangement)>;
    /// `continues`: whether the playlist goes on by itself after the last slide.
    PlaylistRunner(AppContext *c, const PlanFiles *f, std::function<bool()> continues, Opener opener, QObject *parent = nullptr);

    /// The entry the open presentation came from.
    const std::optional<Place> &openPlace() const { return open; }
    /// The entry that was shown last; the playlist goes on from here.
    const std::optional<Place> &shownPlace() const { return shown; }
    /// The same for the announcements, which run beside the main slides.
    const std::optional<Place> &announcedPlace() const { return announced; }
    /// A clip or a picture of the playlist took the place of the slides.
    bool isBetweenPresentations() const { return between; }

    /// A presentation was opened, from an entry or by itself.
    void opened(const std::optional<Place> &at) { between = false; open = at; }
    /// A slide of the open presentation was shown, on the main layer or among the announcements.
    void noteShown(bool asAnnouncement) { if (asAnnouncement) announced = open; else { between = false; shown = open; detour.reset(); } }
    /// Plays the picture, video or sound of an entry.
    void play(const PlaylistItem &item, const Place &at);
    /// One slide on or back within an announcement. After its last one the playlist goes on, and the announcement makes room for what follows.
    bool stepAnnouncement(PresentationDocument *d, int direction);
signals:
    void changed();
private:
    /// Shows the next (or previous) entry that has something to show.
    bool goOn(int d, const std::optional<Place> &from);
    PresentationDocument *detoured() const;

    AppContext *context;
    const PlanFiles *files;
    std::function<bool()> continues;
    Opener opener;
    std::optional<Place> open, shown, announced;
    bool between = false;
    /// Set while the playlist has gone on from the main slides into an announcement. "Next" then goes through that first, although the main slides are still there below it.
    struct Detour { QString announcement; std::optional<QUuid> over; };
    std::optional<Detour> detour;
};

} // namespace amvon
