#pragma once
#include "Questions.h"
#include "SlideSelection.h"

namespace amvon {

/// What slides carry besides their picture: group, label, key, transition, actions, and when the next one follows. Each change is one step of undo. In QML: `Show.changes`.
class SlideChanges : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    /// How the slides of this presentation go on, in words: "Manual", "Every 8 s".
    Q_PROPERTY(QString advance READ advanceSummary NOTIFY changed)
public:
    SlideChanges(AppContext *c, SlideList *s, SlideSelection *chosen, Questions *q, QObject *parent = nullptr);

    void setEnabled(bool on, const Cues &ids);
    void toggleEnabled(const Cues &ids);
    void setLabel(const std::optional<ProLabel> &l, const Cues &ids);
    void setHotKey(std::optional<int> k, const Cues &ids);
    void setTransition(const std::optional<Transition> &t, const Cues &ids);

    // Groups
    void assign(const Cues &ids, const NamedColor &kind);
    /// The slide and all that follow it: a song is grouped from the top down, each choice reaching to the end until the next one. In an arrangement only to the end of the slide's group, because the groups behind it may play earlier as well.
    Cues following(const QString &id) const;
    /// Only the first slide stays selected, so that the next click on a slide further down starts anew.
    void assignFrom(const QString &id, const NamedColor &kind);

    // Auto-advance
    /// Seconds on each slide, for some slides or for all; with `loop` the last slide leads back to the first.
    void setAdvance(std::optional<double> seconds, const std::optional<Cues> &ids, bool loop);
    QString advanceSummary() const;
    /// {seconds, loop, count} the sheet starts with.
    Q_INVOKABLE QVariantMap advanceStart() const;
    Q_INVOKABLE void applyAdvance(double seconds, bool all, bool loop, bool off);

    // Actions
    void add(const QList<ProAction> &actions, const Cues &ids);
    void add(const Command &command, const Cues &ids);
    void removeAction(const QString &id, const QString &cue);
    void removeActions(const Cues &ids);
    void toggleAction(const QString &id, const QString &cue);
signals:
    void changed();
private:
    AppContext *context;
    SlideList *slides;
    SlideSelection *selection;
    Questions *questions;
};

} // namespace amvon
