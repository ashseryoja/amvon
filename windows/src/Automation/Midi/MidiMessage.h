#pragma once
#include "Core/Json.h"
#include <QByteArray>

namespace amvon {

/// A MIDI 1.0 message in the form people use: channels count from 1.
struct MidiMessage {
    enum class Kind { Note, NoteOff, Control, Program, Other };
    Kind kind = Kind::Other;
    int channel = 0, number = 0, value = 0;
    QByteArray bytes;

    /// Nothing for bytes that do not begin a message.
    static std::optional<MidiMessage> from(const QByteArray &bytes);
    static QString noteName(int n);
    QString title() const;
    static QByteArray make(Kind k, int channel, int number, int value);
    /// Splits plain bytes into messages, for example when several were typed in one field. Nothing when some make no sense.
    static std::optional<QList<QByteArray>> split(const QByteArray &bytes);
    static QByteArray bytesOf(const QList<int> &values);
    static QList<int> valuesOf(const QByteArray &bytes);
    bool operator==(const MidiMessage &) const = default;
};

/// Puts messages together from a stream of plain bytes, as old MIDI interfaces send them: with running status, and with clock ticks in the middle of others.
class MidiStream {
public:
    QList<MidiMessage> read(const QByteArray &bytes);
private:
    QByteArray current, sysex;
    int wanted = 0;
    bool isLong = false;
};

} // namespace amvon

AMVON_NAMES(amvon::MidiMessage::Kind, {MidiMessage::Kind::Note, "note"}, {MidiMessage::Kind::NoteOff, "noteOff"}, {MidiMessage::Kind::Control, "control"}, {MidiMessage::Kind::Program, "program"}, {MidiMessage::Kind::Other, "other"})
