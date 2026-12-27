#pragma once
#include "MediaEngine.h"

namespace amvon {

/// Shortcuts of the DJ playlists. They work in every window and also while text is being typed, before anything else that uses the same keys.
class DJKeys : public QObject {
    Q_OBJECT
public:
    enum class Action { Next, Stop };
    static const QList<Action> &actions() { static const QList<Action> l{Action::Next, Action::Stop}; return l; }
    /// Its name in the settings.
    static QString key(Action a) { return a == Action::Next ? QStringLiteral("next") : QStringLiteral("stop"); }
    static QString title(Action a) { return a == Action::Next ? QStringLiteral("Next track") : QStringLiteral("Fade out"); }
    struct Entry { QString id, title; std::optional<KeyShortcut> shortcut; std::function<void()> run; };
    static inline const QString owner = QStringLiteral("dj");
    explicit DJKeys(MediaEngine *e);
    QList<Entry> entries() const;
    std::optional<KeyShortcut> shortcut(Action a) const;
    void setShortcut(Action a, const std::optional<KeyShortcut> &s);
    void perform(Action a);
    /// True when the shortcut belongs to something here. Holding the key down counts once.
    bool trigger(const KeyShortcut &s, bool isRepeat = false);
    /// What uses this shortcut already. Empty: nothing.
    QString user(const KeyShortcut &s, const QString &except = {}) const;
    /// Ctrl+1 to Ctrl+9, then F1 to F12: the first one that nothing uses.
    std::optional<KeyShortcut> free() const;
    void buildMenu();
protected:
    bool eventFilter(QObject *o, QEvent *e) override;
private:
    MediaEngine *engine;
    QStringList menuState;
};

} // namespace amvon
