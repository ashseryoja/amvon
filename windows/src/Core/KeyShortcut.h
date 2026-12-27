#pragma once
#include <QJsonValue>
#include <QKeySequence>
#include <QString>
#include <optional>

class QKeyEvent;

namespace amvon {

/// A key with modifiers, kept as a key position so it also works while a Russian or Armenian keyboard is active.
/// Stored the way the Mac app stores it: position by its Mac number, `Command` for the main modifier. On Windows the main modifier is Ctrl.
struct KeyShortcut {
    enum Flag : quint32 { Shift = 1u << 17, Control = 1u << 18, Option = 1u << 19, Command = 1u << 20 };
    int keyCode = -1;
    quint32 modifiers = 0;

    KeyShortcut() = default;
    KeyShortcut(int keyCode, quint32 modifiers) : keyCode(keyCode), modifiers(modifiers & (Shift | Control | Option | Command)) {}
    explicit KeyShortcut(const QKeyEvent &e);
    /// "Ctrl+Shift+A", "F5", "Alt+Left", "Space". Ctrl means the main modifier: ⌘ on a Mac.
    KeyShortcut(const char *text) : KeyShortcut(parse(QString::fromLatin1(text))) {}
    static KeyShortcut parse(const QString &text);

    bool isValid() const { return keyCode >= 0; }
    bool isFunctionKey() const;
    /// Bare letters and digits stay free: they start song groups and pick slides.
    bool isAllowed() const;
    bool worksWhileTyping() const;
    /// "A", "F5", "Left".
    QString keyName() const;
    /// The way this computer writes shortcuts: "Ctrl+Alt+A" on Windows, "⌥⌘A" on a Mac.
    QString title() const;
    /// The modifiers as Windows has them: ⌘ is Ctrl, ⌥ is Alt, and ⌃, which Windows does not have, is Ctrl+Alt. So ⌃1 and ⌘1 of a Mac stay two shortcuts.
    static quint32 onWindows(quint32 modifiers);
    QString windowsTitle() const;
    /// The same key pressed, with the modifiers this computer has.
    bool matches(const KeyShortcut &o) const;
    bool matches(const QKeyEvent &e) const { return matches(KeyShortcut(e)); }

    /// The letter or digit at this key in the Latin layout, whatever layout is active. Empty for other keys.
    QString character() const;
    /// The position of the pressed key by its Mac number, or -1.
    static int position(const QKeyEvent &e);
    /// True while a shortcut is being typed in, so that none is carried out.
    static bool isRecording;

    QJsonValue toJson() const;
    bool fromJson(const QJsonValue &j);
    bool operator==(const KeyShortcut &) const = default;
};

} // namespace amvon
