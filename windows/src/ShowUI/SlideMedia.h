#pragma once
#include "SlideChanges.h"

namespace amvon {

/// Pictures, videos and sounds that come with slides. A file that is in a bin has its settings there, so a change goes to both places.
class SlideMedia : public QObject {
    Q_OBJECT
public:
    SlideMedia(AppContext *c, SlideList *s, SlideChanges *m, const OptionsModel *o, QObject *parent = nullptr) : QObject(parent), context(c), slides(s), changes(m), options(o) {}
    /// The first picture, video or sound of each kind that these slides bring along, with the settings that count: those of the bin, if the file is in it.
    QList<MediaItem> of(const Cues &ids) const;
    /// Size and end of the media of one kind on these slides. The bin has the last word on its files, so it changes with them, as one step of undo; and so does what is on air.
    void change(MediaItem::Kind kind, const Cues &ids, const std::function<void(MediaItem &)> &f);
    /// Pictures, videos and sounds. Several files go to the following slides, one each.
    bool attach(const QList<MediaItem> &items, const QString &id);
    void choose(const Cues &ids);

    // The bins
    std::optional<MediaItem> binItem(const QString &path) const;
    /// True when something in the bin changed.
    bool changeBin(const QSet<QString> &paths, const std::function<void(MediaItem &)> &f);
private:
    /// Where a file is now.
    QString here(const QString &path) const;
    ProAction start(const MediaItem &m) const;

    AppContext *context;
    SlideList *slides;
    SlideChanges *changes;
    const OptionsModel *options;
};

} // namespace amvon
