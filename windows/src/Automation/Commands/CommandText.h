#pragma once
#include "Core/Feature.h"

namespace amvon {

/// Plain names for commands, the same in every list, menu and window of this module.
class CommandText {
public:
    explicit CommandText(AppContext *c) : context(c) {}
    static QString layer(OutputLayer l);
    /// `position`: which occurrence of a slide is meant when an arrangement repeats its group.
    QString title(const Command &c, std::optional<int> position = std::nullopt) const;
    static QString symbol(const Command &c);
    QList<MediaItem> inputs() const;
    /// Opens the presentation if needed. Nothing when its file is gone.
    PresentationDocument *document(const QString &path) const;
    struct Section { QString title; QList<Command> commands; };
    /// Everything that can be picked from a list. Slides and typed text have their own fields next to it.
    QList<Section> sections() const;
private:
    AppContext *context;
};

} // namespace amvon
