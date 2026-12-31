#pragma once
#include "Core/EditedList.h"
#include "Core/Feature.h"
#include "Menus.h"
#include "Screens/Looks/LookController.h"
#include "Screens/Looks/LooksPage.h"
#include "Screens/Looks/MasksPage.h"
#include "Screens/Outputs/Destination.h"
#include "Screens/Outputs/OutputController.h"
#include "Screens/Stage/StagePage.h"
#include "ScreensPage.h"
#include <qqmlregistration.h>
#include <utility>

namespace amvon::setup {

/// What the pages of the window “Screens” share. In QML: `Setup`.
class ScreensModel : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Setup)
    QML_SINGLETON
    /// Where the window is, so menus and buttons can point it somewhere: screens, looks, stage, masks.
    Q_PROPERTY(QString section READ section WRITE setSection NOTIFY sectionChanged)
    Q_PROPERTY(amvon::setup::ScreensPage *screens READ screens CONSTANT)
    Q_PROPERTY(amvon::setup::LooksPage *looks READ looks CONSTANT)
    Q_PROPERTY(amvon::setup::StagePage *stage READ stage CONSTANT)
    Q_PROPERTY(amvon::setup::MasksPage *masks READ masks CONSTANT)
    /// Takes back what was changed in the window, never anything of the open song.
    Q_PROPERTY(amvon::UndoHub *undo READ undo CONSTANT)
    Q_PROPERTY(bool identifying READ isIdentifying WRITE setIdentifying NOTIFY identifyingChanged)
    // Settings
    Q_PROPERTY(bool turnsOnAudience READ turnsOnAudience WRITE setTurnsOnAudience NOTIFY settingsChanged)
    Q_PROPERTY(bool turnsOnStage READ turnsOnStage WRITE setTurnsOnStage NOTIFY settingsChanged)
    Q_PROPERTY(bool controlsSlides READ controlsSlides WRITE setControlsSlides NOTIFY settingsChanged)
    /// {draw, main, isLate}: how long drawing takes, in words. The page asks for it once a second while it is seen.
    Q_PROPERTY(QVariantMap speed READ speed NOTIFY speedChanged)
public:
    ScreensModel(AppContext *context, OutputController *outputs, LookController *looks, Store<ScreensPreferences> *preferences, QObject *parent = nullptr);
    ~ScreensModel() override;
    static ScreensModel *instance();
    static ScreensModel *create(QQmlEngine *, QJSEngine *);

    AppContext *const context;
    OutputController *const outputs;
    LookController *const lookController;
    Store<ScreensPreferences> *const preferences;
    EditedList<ScreenSpec> screenList;
    EditedList<StageLayoutSpec> layoutList;
    EditedList<MaskSpec> maskList;
    Menus menus;
    /// Chosen in the lists; without a choice the first one is.
    QUuid screen, layout, mask;
    /// The screen whose signal or part of a display is set by numbers although it has one of the usual ones.
    std::optional<QUuid> wantsOwnFormat, wantsOwnPart;

    const QString &section() const { return where; }
    void setSection(const QString &s) { if (s == where) return; where = s; emit sectionChanged(); }
    /// Opens the window on one of its pages.
    Q_INVOKABLE void open(const QString &section);
    UndoHub *undo() const { return &lookController->undo; }
    ScreensPage *screens() const { return screensPage.get(); }
    LooksPage *looks() const { return looksPage.get(); }
    StagePage *stage() const { return stagePage.get(); }
    MasksPage *masks() const { return masksPage.get(); }
    bool isIdentifying() const { return outputs->isIdentifying(); }
    void setIdentifying(bool on) { outputs->keepIdentifying(on); }
    /// Menus of the window, see `Menus`.
    Q_INVOKABLE QVariantList menu(const QString &name, const QString &argument = {}) { return menus.open(name, argument); }
    Q_INVOKABLE void pick(int id) { menus.pick(id); }
    /// In front of another entry of its list, or to the end. `list`: the name of its menu: screen, look, layout, mask.
    Q_INVOKABLE void move(const QString &list, const QString &id, const QString &before);

    // Deleting
    /// At once, with a message that offers to take it back. What somebody sees right now is asked about first, see `asking`.
    Q_INVOKABLE void remove(const QString &list, const QString &id);
    /// The answer to `asking` was yes.
    Q_INVOKABLE void confirm() { if (const auto run = std::exchange(deletion, {})) run(); }
    /// Says what is gone, with the way back.
    void say(const QString &text) { context->postUndoable(text, undo()); }

    ScreensPreferences settings() const { return preferences->items().isEmpty() ? ScreensPreferences() : preferences->items().first(); }
    template<class F> void editSettings(F change) { auto s = settings(); change(s); preferences->set({s}); }
    bool turnsOnAudience() const { return settings().turnsOnAudience; }
    void setTurnsOnAudience(bool v) { editSettings([&](auto &s) { s.turnsOnAudience = v; }); }
    bool turnsOnStage() const { return settings().turnsOnStage; }
    void setTurnsOnStage(bool v) { editSettings([&](auto &s) { s.turnsOnStage = v; }); }
    bool controlsSlides() const { return settings().controlsSlidesFromOutputs; }
    void setControlsSlides(bool v) { editSettings([&](auto &s) { s.controlsSlidesFromOutputs = v; }); }

    QVariantMap speed() const;
    Q_INVOKABLE void measureSpeed() { emit speedChanged(); }

    // Screens
    QUuid addScreen(bool isStage, const Destination &to = Destination::nowhere(), const ScreenSpec::Arrangement &arrangement = {}, const std::optional<ProSize> &size = std::nullopt);
    /// The copy looks the same but has no output yet: two screens cannot fill one display.
    std::optional<QUuid> duplicateScreen(const QUuid &id);
    void deleteScreen(const QUuid &id);
    /// Signals are told apart by their names alone, so each gets one of its own.
    QString freeSignalName() const;
signals:
    void sectionChanged();
    void identifyingChanged();
    void settingsChanged();
    void speedChanged();
    /// `why`: what people would notice.
    void asking(const QString &name, const QString &why);
private:
    void ask(const QString &name, const QString &why, std::function<void()> run);
    std::function<void()> deletion;
    QString where = QStringLiteral("screens");
    std::unique_ptr<ScreensPage> screensPage;
    std::unique_ptr<LooksPage> looksPage;
    std::unique_ptr<StagePage> stagePage;
    std::unique_ptr<MasksPage> masksPage;
};

/// What can be done with an entry of a list, for its row and for the menu beside its name. `among`: which entries are shown together.
template<class T> MenuRows itemMenu(ScreensModel *model, EditedList<T> &list, const QString &kind, const QUuid &id, const std::function<void()> &duplicate, const std::function<bool(const T &)> &among = {})
{
    QList<QUuid> peers;
    for (const auto &x : list.items()) if (!among || among(x)) peers.append(x.id);
    if (!peers.contains(id)) return {};
    return {MenuRow(QStringLiteral("Move up"), [&list, id, among] { list.move(id, -1, among); }, peers.first() != id), MenuRow(QStringLiteral("Move down"), [&list, id, among] { list.move(id, 1, among); }, peers.last() != id), MenuRow::line(),
            MenuRow(QStringLiteral("Duplicate"), duplicate), MenuRow(QStringLiteral("Delete"), [model, kind, id] { model->remove(kind, text(id)); }, list.canDelete()).asDanger()};
}

} // namespace amvon::setup
