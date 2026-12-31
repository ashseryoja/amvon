#pragma once
#include "Core/EditedList.h"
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

    /// Takes back what was changed in the window “Screens”.
    UndoHub undo;
    /// The saved Looks. Change one through `edit`, which keeps the screens as they are.
    EditedList<LookSpec> list;

    const QList<LookSpec> &presets() const { return list.items(); }
    /// What the screens show now.
    LookSpec current() const { return context->look(); }
    /// The saved Look that `current` started from. Nothing after it was deleted.
    std::optional<LookSpec> preset() const;
    bool isEdited() const;

    // On air
    bool apply(const QUuid &id);
    /// `what`: see `EditedList::change`.
    void editLive(const Change &change, const QString &what = {});
    void revert();
    void saveLive();
    QUuid saveLiveAs(const QString &name);

    // Saved Looks
    void edit(const QUuid &id, const Change &change, const QString &what = {});
    /// A new name is not a change to the picture, so it reaches the live copy too.
    void rename(const QUuid &id, const QString &name);
    QUuid create();
    std::optional<QUuid> duplicate(const QUuid &id);
    /// The last Look stays, because something has to say what the screens show.
    void remove(const QUuid &id);
    /// For what every Look says about one screen, the one on air included. `name`: for the menu.
    void changeAll(const QString &name, const Change &change);
    /// Asks through the command centre, so recorders and remotes hear about it.
    void use(const QUuid &id);
signals:
    void changed();
private:
    struct OnAir { QUuid id; std::optional<LookSpec> edited; bool operator==(const OnAir &) const = default; };
    OnAir onAir() const { return {context->live()->look(), context->live()->editedLook()}; }
    void put(const OnAir &next, const QString &name, const QString &what = {});
    bool needsKeeping(const QUuid &id) const;
    void keepLive(const QUuid &id);
    void remember();
    AppContext *context;
    Store<ScreensPreferences> *preferences;
    bool waiting = false;
};

} // namespace amvon
