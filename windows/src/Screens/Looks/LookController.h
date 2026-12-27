#pragma once
#include "Core/Feature.h"
#include "Screens/Outputs/Preferences.h"

namespace amvon {

/// The Look on air and the saved ones. What is on air can be changed freely; a saved Look changes only when asked,
/// and changing a saved Look never touches the screens until it is applied.
class LookController : public QObject {
    Q_OBJECT
public:
    using Change = std::function<void(LookSpec &)>;
    LookController(AppContext *context, Store<ScreensPreferences> *preferences, QObject *parent = nullptr);
    ~LookController() override;
    /// The one of the running program.
    static LookController *instance();

    const QList<LookSpec> &presets() const;
    /// What the screens show now.
    LookSpec current() const { return context->look(); }
    /// The saved Look that `current` started from. Nothing after it was deleted.
    std::optional<LookSpec> preset() const;
    bool isEdited() const;

    // On air
    bool apply(const QUuid &id);
    void editLive(const Change &change);
    void revert();
    void saveLive();
    QUuid saveLiveAs(const QString &name);

    // Saved Looks
    void edit(const QUuid &id, const Change &change);
    /// A new name is not a change to the picture, so it reaches the live copy too.
    void rename(const QUuid &id, const QString &name);
    QUuid create();
    std::optional<QUuid> duplicate(const QUuid &id);
    /// The last Look stays, because something has to say what the screens show.
    void remove(const QUuid &id);
    void move(const QUuid &id, int by);
    /// Asks through the command centre, so recorders and remotes hear about it.
    void use(const QUuid &id);
signals:
    void changed();
private:
    void keepLive(const QUuid &id);
    void remember();
    QString free(const QString &name) const;
    AppContext *context;
    Store<ScreensPreferences> *preferences;
    bool waiting = false;
};

} // namespace amvon
