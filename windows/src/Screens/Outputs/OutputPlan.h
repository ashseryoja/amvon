#pragma once
#include "Displays.h"
#include <QSet>

namespace amvon {

/// Which output windows should exist right now, worked out from the screens, the connected displays and what is switched on.
/// It has no side effects, so plugging, unplugging and every arrangement can be tested without a display.
struct OutputPlan {
    struct Key {
        QUuid screen;
        int output = 0;
        bool operator==(const Key &) const = default;
        friend size_t qHash(const Key &k, size_t seed = 0) noexcept { return qHashMulti(seed, k.screen, k.output); }
    };
    struct Place {
        enum class Kind { Display, Window, NDI };
        Kind kind = Kind::Window;
        DisplayInfo display;    ///< Display: where
        QRectF frame;           ///< Display: the part of it, in the units of `DisplayInfo::frame`
        /// Moving to another place of the same sort keeps the window.
        bool isSameSort(const Place &o) const { return kind == o.kind; }
        bool operator==(const Place &) const = default;
    };
    /// Parts of an output's width that overlap its neighbours.
    struct Blend { double left = 0, right = 0; bool operator==(const Blend &) const = default; };
    struct Item {
        Key key;
        Place place;
        QString title;
        bool isStage = false;
        /// The part of the screen shown here, as fractions from the top left.
        QRectF region{0, 0, 1, 1};
        /// Size of the whole screen in its own units.
        ProSize size;
        Blend blend;
        OutputTarget target;
        /// Width to height of what this output shows.
        double aspect() const { return qMax(0.01, size.width * region.width()) / qMax(0.01, size.height * region.height()); }
        bool operator==(const Item &) const = default;
    };
    struct Problem {
        enum class Kind { Disconnected, CoversOperator, NeedsNDI, NeedsSDK, NotAssigned, Taken, SameName };
        Key key;
        QString screen;
        Kind kind = Kind::NotAssigned;
        QString name;           ///< the display, signal, other screen or SDK meant
        quint32 display = 0;    ///< CoversOperator
        QString text() const;
        bool operator==(const Problem &) const = default;
    };
    QList<Item> items;
    QList<Problem> problems;
    bool operator==(const OutputPlan &) const = default;

    /// `occupied`: displays with one of the operator's windows. `allowed`: those the operator agreed to cover. `ndi`: its library is there.
    static OutputPlan make(const QList<ScreenSpec> &screens, const QList<DisplayInfo> &displays, bool audience, bool stage, const QSet<quint32> &occupied = {}, const QSet<quint32> &allowed = {}, bool ndi = false);
};

/// One output in use: the part of the screen it shows, and its overlap with the neighbours.
struct OutputRegion { int index = 0; QRectF region; OutputPlan::Blend blend; };
QList<OutputRegion> regions(const ScreenSpec &s);
/// How many outputs the arrangement uses.
int outputCount(const ScreenSpec &s);
/// Size of what one output shows.
ProSize outputSize(const ScreenSpec &s);
/// Makes the whole screen as large as its outputs of this size together.
void fill(ScreenSpec &s, const ProSize &one);
/// Changes the arrangement and keeps the picture on each output in shape: two displays side by side make a screen twice as wide.
void rearrange(ScreenSpec &s, const ScreenSpec::Arrangement &a);
/// Gives the arrangement as many outputs as it needs and keeps the ones already set up.
void fitOutputs(ScreenSpec &s);
/// The part of a display used by this output, in the units of `d`. Both count from the top left.
QRectF area(const OutputTarget &t, const QRectF &d);

} // namespace amvon
