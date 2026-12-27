#pragma once
#include "Core/Feature.h"

namespace amvon {

/// What commands are called, what they need and whether they can work, for macros and their editor.
namespace commands {

enum class Kind { Slide, NextSlide, PreviousSlide, Media, Audio, Playlist, VideoInput, Prop, Timer, ShowTimer, AdjustTimer, Look, StageLayout, Clear, ClearGroup, ClearAll, Macro, Timeline, Record, Midi, Retired };
inline constexpr Kind allKinds[] = {Kind::Slide, Kind::NextSlide, Kind::PreviousSlide, Kind::Media, Kind::Audio, Kind::Playlist, Kind::VideoInput, Kind::Prop, Kind::Timer, Kind::ShowTimer, Kind::AdjustTimer,
                                    Kind::Look, Kind::StageLayout, Kind::Clear, Kind::ClearGroup, Kind::ClearAll, Kind::Macro, Kind::Timeline, Kind::Record, Kind::Midi, Kind::Retired};
struct Group { QString title; QList<Kind> kinds; };
/// The ones that can be added. Clear groups come only with imported macros.
const QList<Group> &groups();
Kind kind(const Command &c);
QString title(Kind k);
QString symbol(Kind k);
/// A sensible first version, or nothing when there is nothing to choose from yet; `missing` then says what to add.
std::optional<Command> make(Kind k, AppContext &c);
QString missing(Kind k);

/// Running past the first or last slide is normal; the rest should be noticed.
bool failureMatters(const Command &c);
QString failure(const Command &c);
/// Why this cannot work now, or nothing.
QString problem(const Command &c, AppContext &context);
/// Plain words for lists and reports.
QString summary(const Command &c, AppContext &context);

/// Video inputs the media bin knows about.
QList<MediaItem> inputs(const Workspace &ws);
/// Playlists of the DJ panel.
QList<MediaPlaylist> djPlaylists(const Workspace &ws);

} // namespace commands

/// The three-byte messages people use; anything else is edited as bytes.
struct MidiParts {
    enum class Kind { NoteOn = 0x90, NoteOff = 0x80, ControlChange = 0xB0, ProgramChange = 0xC0 };
    static constexpr Kind kinds[] = {Kind::NoteOn, Kind::NoteOff, Kind::ControlChange, Kind::ProgramChange};
    Kind kind = Kind::NoteOn;
    int channel = 1, first = 60, second = 100;
    static std::optional<MidiParts> from(const QList<int> &bytes);
    QList<int> bytes() const;
    QString title() const;
    static QString title(Kind k);
    static QString firstName(Kind k);
    static QString secondName(Kind k);
    static QString noteName(int note);
    static QString hex(const QList<int> &bytes);
    static std::optional<QList<int>> fromHex(const QString &s);
};

} // namespace amvon
