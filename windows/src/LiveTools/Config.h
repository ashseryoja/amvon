#pragma once
#include "Core/Feature.h"
#include "TimerMath.h"
#include <QPointer>
#include <type_traits>
#include <utility>

namespace amvon {

/// How a timer looks when it is shown over the slides by itself. All timers share it.
struct TimerLook {
    /// The slide the digits are drawn on. Nothing is the look a new workspace starts with.
    std::optional<QByteArray> slide;
    Transition transition{Transition::Kind::Dissolve, 0.3};
    QJsonValue toJson() const { json::Writer w; w("slide", slide); w("transition", transition); return w.o; }
    bool fromJson(const QJsonValue &j);
    bool operator==(const TimerLook &) const = default;
};

/// Everything this module remembers beyond the shared lists. Unknown or missing keys never make the file unreadable.
struct LiveToolsConfig {
    struct Defaults {
        TimerStyle timerStyle;
        double timerSeconds = 300;
        bool timerOverrun = false;
        Transition propTransition{Transition::Kind::Dissolve, 0.5};
        std::optional<double> propAutoClear;
        template<class V, class S> static void fields(V &v, S &s) { v("timerStyle", s.timerStyle); v("timerSeconds", s.timerSeconds); v("timerOverrun", s.timerOverrun); v("propTransition", s.propTransition); v("propAutoClear", s.propAutoClear); }
        bool operator==(const Defaults &) const = default;
    };
    Defaults defaults;
    /// On the screen, for every timer. The format and colours beside it are `defaults.timerStyle`.
    TimerLook timerLook;
    /// Timers with a format and colours of their own.
    QMap<QString, TimerStyle> timerStyles;
    QMap<QString, KeyShortcut> macroShortcuts;
    /// Collections in the user's order, including empty ones.
    QStringList propCollections, macroCollections;
    bool onePropAtATime = false, macrosAsList = false;
    template<class V, class S> static void fields(V &v, S &s)
    {
        v("defaults", s.defaults); v("timerLook", s.timerLook); v("timerStyles", s.timerStyles); v("macroShortcuts", s.macroShortcuts);
        v("propCollections", s.propCollections); v("macroCollections", s.macroCollections); v("onePropAtATime", s.onePropAtATime); v("macrosAsList", s.macrosAsList);
    }
    bool operator==(const LiveToolsConfig &) const = default;
};

/// `Settings/live-tools.json` in the workspace.
class LiveToolsSettings : public QObject {
    Q_OBJECT
public:
    explicit LiveToolsSettings(Workspace &ws, QObject *parent = nullptr);
    const LiveToolsConfig &config() const { return current; }
    template<class F> void edit(F change) { LiveToolsConfig c = current; change(c); set(c); }
    void set(const LiveToolsConfig &c);
    /// One value as a step of undo. `at` finds it: `[](LiveToolsConfig &c) -> auto & { return c.timerLook; }`.
    /// `key`: what is dragged or typed, whose changes are one step while they follow each other at once.
    template<class At> void change(const QString &name, UndoHub &undo, At at, const std::decay_t<std::invoke_result_t<At, LiveToolsConfig &>> &to, const QString &key = {})
    {
        using V = std::decay_t<std::invoke_result_t<At, LiveToolsConfig &>>;
        LiveToolsConfig now = current;
        undo.change<V>(name, place(key), at(now), to, [self = QPointer<LiveToolsSettings>(this), at](const V &v) { if (self) self->edit([&](LiveToolsConfig &c) { at(c) = v; }); });
    }
    TimerStyle style(const QUuid &timer) const { return current.timerStyles.value(text(timer), current.defaults.timerStyle); }
    bool hasStyle(const QUuid &timer) const { return current.timerStyles.contains(text(timer)); }
    void setStyle(const std::optional<TimerStyle> &s, const QUuid &timer);
    void setStyle(const QString &name, UndoHub &undo, const std::optional<TimerStyle> &s, const QUuid &timer, const QString &key = {});
    std::optional<KeyShortcut> shortcut(const QString &macro) const;
    void setShortcut(const QString &name, UndoHub &undo, const std::optional<KeyShortcut> &s, const QString &macro);
    void flush() { store.flush(); }
signals:
    void changed();
private:
    static QString place(const QString &key) { return key.isEmpty() ? key : QStringLiteral("live-tools/") + key; }
    Store<LiveToolsConfig> store;
    LiveToolsConfig current;
};

} // namespace amvon
