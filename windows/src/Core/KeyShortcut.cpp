#include "KeyShortcut.h"
#include <QHash>
#include <QJsonObject>
#include <QKeyEvent>

namespace amvon {

bool KeyShortcut::isRecording = false;

namespace {
struct Key { int position; const char *name; int scan; }; // Mac number, name, PC scan code (with 0x100 for the extended keys)
const Key keys[] = {
    {0, "A", 0x1E}, {1, "S", 0x1F}, {2, "D", 0x20}, {3, "F", 0x21}, {4, "H", 0x23}, {5, "G", 0x22}, {6, "Z", 0x2C}, {7, "X", 0x2D}, {8, "C", 0x2E}, {9, "V", 0x2F}, {11, "B", 0x30},
    {12, "Q", 0x10}, {13, "W", 0x11}, {14, "E", 0x12}, {15, "R", 0x13}, {16, "Y", 0x15}, {17, "T", 0x14}, {31, "O", 0x18}, {32, "U", 0x16}, {34, "I", 0x17}, {35, "P", 0x19},
    {37, "L", 0x26}, {38, "J", 0x24}, {40, "K", 0x25}, {45, "N", 0x31}, {46, "M", 0x32},
    {18, "1", 0x02}, {19, "2", 0x03}, {20, "3", 0x04}, {21, "4", 0x05}, {23, "5", 0x06}, {22, "6", 0x07}, {26, "7", 0x08}, {28, "8", 0x09}, {25, "9", 0x0A}, {29, "0", 0x0B},
    {27, "-", 0x0C}, {24, "=", 0x0D}, {33, "[", 0x1A}, {30, "]", 0x1B}, {41, ";", 0x27}, {39, "'", 0x28}, {50, "`", 0x29}, {42, "\\", 0x2B}, {43, ",", 0x33}, {47, ".", 0x34}, {44, "/", 0x35},
    {49, "Space", 0x39}, {36, "Return", 0x1C}, {76, "Enter", 0x11C}, {48, "Tab", 0x0F}, {51, "Backspace", 0x0E}, {117, "Delete", 0x153}, {53, "Escape", 0x01},
    {123, "Left", 0x14B}, {124, "Right", 0x14D}, {126, "Up", 0x148}, {125, "Down", 0x150}, {115, "Home", 0x147}, {119, "End", 0x14F}, {116, "Page Up", 0x149}, {121, "Page Down", 0x151},
    {122, "F1", 0x3B}, {120, "F2", 0x3C}, {99, "F3", 0x3D}, {118, "F4", 0x3E}, {96, "F5", 0x3F}, {97, "F6", 0x40}, {98, "F7", 0x41}, {100, "F8", 0x42}, {101, "F9", 0x43}, {109, "F10", 0x44},
    {103, "F11", 0x57}, {111, "F12", 0x58}, {105, "F13", 0x64}, {107, "F14", 0x65}, {113, "F15", 0x66}, {106, "F16", 0x67}, {64, "F17", 0x68}, {79, "F18", 0x69}, {80, "F19", 0x6A}, {90, "F20", 0x6B},
    {82, "Num 0", 0x52}, {83, "Num 1", 0x4F}, {84, "Num 2", 0x50}, {85, "Num 3", 0x51}, {86, "Num 4", 0x4B}, {87, "Num 5", 0x4C}, {88, "Num 6", 0x4D}, {89, "Num 7", 0x47}, {91, "Num 8", 0x48}, {92, "Num 9", 0x49},
    {65, "Num .", 0x53}, {67, "Num *", 0x37}, {69, "Num +", 0x4E}, {75, "Num /", 0x135}, {78, "Num -", 0x4A},
};
const Key *byPosition(int p) { for (const auto &k : keys) if (k.position == p) return &k; return nullptr; }
int qtKeyPosition(int key)
{
    // Used for events without a native code, such as those made in tests and those of remote desktops.
    if (key >= Qt::Key_A && key <= Qt::Key_Z) { const char n[] = {char(key), 0}; for (const auto &k : keys) if (!qstrcmp(k.name, n)) return k.position; }
    if (key >= Qt::Key_0 && key <= Qt::Key_9) { const char n[] = {char(key), 0}; for (const auto &k : keys) if (!qstrcmp(k.name, n)) return k.position; }
    if (key >= Qt::Key_F1 && key <= Qt::Key_F20) { const QByteArray n = "F" + QByteArray::number(key - Qt::Key_F1 + 1); for (const auto &k : keys) if (n == k.name) return k.position; }
    static const QHash<int, int> others{{Qt::Key_Space, 49}, {Qt::Key_Return, 36}, {Qt::Key_Enter, 76}, {Qt::Key_Tab, 48}, {Qt::Key_Backtab, 48}, {Qt::Key_Backspace, 51}, {Qt::Key_Delete, 117}, {Qt::Key_Escape, 53},
        {Qt::Key_Left, 123}, {Qt::Key_Right, 124}, {Qt::Key_Up, 126}, {Qt::Key_Down, 125}, {Qt::Key_Home, 115}, {Qt::Key_End, 119}, {Qt::Key_PageUp, 116}, {Qt::Key_PageDown, 121},
        {Qt::Key_Minus, 27}, {Qt::Key_Equal, 24}, {Qt::Key_Plus, 24}, {Qt::Key_BracketLeft, 33}, {Qt::Key_BracketRight, 30}, {Qt::Key_Semicolon, 41}, {Qt::Key_Apostrophe, 39}, {Qt::Key_QuoteLeft, 50}, {Qt::Key_Backslash, 42}, {Qt::Key_Comma, 43}, {Qt::Key_Period, 47}, {Qt::Key_Slash, 44}};
    return others.value(key, -1);
}
quint32 flags(Qt::KeyboardModifiers m)
{
    quint32 f = 0;
    if (m & Qt::ControlModifier) f |= KeyShortcut::Command; // Qt calls ⌘ "Control" on a Mac
    if (m & Qt::MetaModifier) f |= KeyShortcut::Control;
    if (m & Qt::AltModifier) f |= KeyShortcut::Option;
    if (m & Qt::ShiftModifier) f |= KeyShortcut::Shift;
    return f;
}
} // namespace

int KeyShortcut::position(const QKeyEvent &e)
{
#if defined(Q_OS_WIN)
    if (const int scan = int(e.nativeScanCode())) for (const auto &k : keys) if (k.scan == scan) return k.position;
#elif defined(Q_OS_MACOS)
    // Zero is the letter A as well as "no native code".
    if (e.nativeVirtualKey() && byPosition(int(e.nativeVirtualKey()))) return int(e.nativeVirtualKey());
    if (e.nativeScanCode() && !e.nativeVirtualKey()) return 0;
#endif
    return qtKeyPosition(e.key());
}
KeyShortcut::KeyShortcut(const QKeyEvent &e) : KeyShortcut(position(e), flags(e.modifiers())) {}
KeyShortcut KeyShortcut::parse(const QString &text)
{
    KeyShortcut s;
    QString rest = text;
    const std::pair<const char *, quint32> names[] = {{"Ctrl+", Command}, {"Alt+", Option}, {"Shift+", Shift}, {"Meta+", Control}};
    for (bool found = true; found;) {
        found = false;
        for (const auto &[n, f] : names) if (rest.startsWith(QLatin1String(n), Qt::CaseInsensitive)) { s.modifiers |= f; rest = rest.mid(qstrlen(n)); found = true; }
    }
    if (rest == u"+") rest = QStringLiteral("=");
    for (const auto &k : keys) if (!rest.compare(QLatin1String(k.name), Qt::CaseInsensitive)) { s.keyCode = k.position; break; }
    if (s.keyCode < 0) s.modifiers = 0;
    return s;
}
bool KeyShortcut::isFunctionKey() const { const auto *k = byPosition(keyCode); return k && k->name[0] == 'F' && k->name[1]; }
bool KeyShortcut::isAllowed() const { return keyCode != 53 && byPosition(keyCode) && (isFunctionKey() || modifiers & (Command | Control | Option)); }
QString KeyShortcut::keyName() const { const auto *k = byPosition(keyCode); return k ? QString::fromLatin1(k->name) : QString(); }
QString KeyShortcut::character() const { const auto *k = byPosition(keyCode); return k && !k->name[1] ? QString::fromLatin1(k->name) : QString(); }
quint32 KeyShortcut::onWindows(quint32 m) { return m & Control ? (m & Shift) | Command | Option : m; }
bool KeyShortcut::worksWhileTyping() const
{
#ifndef Q_OS_MACOS
    // Ctrl+Alt is what AltGr sends, and AltGr types letters on many keyboards.
    if ((onWindows(modifiers) & (Command | Option)) == (Command | Option) && !isFunctionKey()) return false;
#endif
    return isFunctionKey() || modifiers & (Command | Control);
}
QString KeyShortcut::windowsTitle() const
{
    if (!isValid()) return {};
    const quint32 m = onWindows(modifiers);
    QString t;
    if (m & Command) t += QStringLiteral("Ctrl+");
    if (m & Option) t += QStringLiteral("Alt+");
    if (m & Shift) t += QStringLiteral("Shift+");
    const QString n = keyName();
    static const QHash<QString, QString> names{{"Return", "Enter"}, {"Escape", "Esc"}, {"Left", "←"}, {"Right", "→"}, {"Up", "↑"}, {"Down", "↓"}, {"Page Up", "PgUp"}, {"Page Down", "PgDn"}, {"Delete", "Del"}};
    return t + names.value(n, n);
}
QString KeyShortcut::title() const
{
#ifdef Q_OS_MACOS
    if (!isValid()) return {};
    static const QHash<QString, QString> signs{{"Return", "↩"}, {"Tab", "⇥"}, {"Backspace", "⌫"}, {"Delete", "⌦"}, {"Left", "←"}, {"Right", "→"}, {"Up", "↑"}, {"Down", "↓"}, {"Home", "↖"}, {"End", "↘"}, {"Page Up", "⇞"}, {"Page Down", "⇟"}, {"Escape", "⎋"}};
    QString t;
    if (modifiers & Control) t += u'⌃';
    if (modifiers & Option) t += u'⌥';
    if (modifiers & Shift) t += u'⇧';
    if (modifiers & Command) t += u'⌘';
    const QString n = keyName();
    return t + signs.value(n, n);
#else
    return windowsTitle();
#endif
}
bool KeyShortcut::matches(const KeyShortcut &o) const
{
    if (!isValid() || keyCode != o.keyCode) return false;
#ifdef Q_OS_MACOS
    return modifiers == o.modifiers;
#else
    return onWindows(modifiers) == onWindows(o.modifiers);
#endif
}
QJsonValue KeyShortcut::toJson() const { return QJsonObject{{"keyCode", keyCode}, {"modifiers", qint64(modifiers)}}; }
bool KeyShortcut::fromJson(const QJsonValue &j) { if (!j.isObject()) return false; *this = KeyShortcut(j["keyCode"].toInt(-1), quint32(j["modifiers"].toInteger())); return true; }

} // namespace amvon
