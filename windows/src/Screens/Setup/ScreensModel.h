#pragma once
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
    Menus menus;
    /// Chosen in the lists; without a choice the first one is.
    QUuid screen, layout, mask;
    /// The screen whose signal or part of a display is set by numbers although it has one of the usual ones.
    std::optional<QUuid> wantsOwnFormat, wantsOwnPart;

    const QString &section() const { return where; }
    void setSection(const QString &s) { if (s == where) return; where = s; emit sectionChanged(); }
    /// Opens the window on one of its pages.
    Q_INVOKABLE void open(const QString &section);
    ScreensPage *screens() const { return screensPage.get(); }
    LooksPage *looks() const { return looksPage.get(); }
    StagePage *stage() const { return stagePage.get(); }
    MasksPage *masks() const { return masksPage.get(); }
    bool isIdentifying() const { return outputs->isIdentifying(); }
    void setIdentifying(bool on) { outputs->keepIdentifying(on); }
    /// Menus of the window, see `Menus`.
    Q_INVOKABLE QVariantList menu(const QString &name, const QString &argument = {}) { return menus.open(name, argument); }
    Q_INVOKABLE void pick(int id) { menus.pick(id); }
    /// Colour, position and size are numbers people type; this is the one spelling of them.
    static QString free(const QString &base, const QStringList &used);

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
    QUuid addScreen(bool isStage);
    QUuid addScreen(bool isStage, const Destination &to, const ScreenSpec::Arrangement &arrangement = {}, const std::optional<ProSize> &size = std::nullopt);
    /// The copy looks the same but has no output yet: two screens cannot fill one display.
    std::optional<QUuid> duplicateScreen(const QUuid &id);
    void deleteScreen(const QUuid &id);
    void moveScreen(const QUuid &id, int by);
    /// Signals are told apart by their names alone, so each gets one of its own.
    QString freeSignalName() const;
signals:
    void sectionChanged();
    void identifyingChanged();
    void settingsChanged();
    void speedChanged();
private:
    QStringList screenNames() const;
    QString where = QStringLiteral("screens");
    std::unique_ptr<ScreensPage> screensPage;
    std::unique_ptr<LooksPage> looksPage;
    std::unique_ptr<StagePage> stagePage;
    std::unique_ptr<MasksPage> masksPage;
};

/// Reads "Move up", "Move down" and changes a list in the store.
template<class T> void moveItem(Store<T> &store, const QUuid &id, int by, const std::function<bool(const T &)> &among = {})
{
    const auto &l = store.items();
    const auto from = store.indexOf(id);
    if (from < 0) return;
    QList<qsizetype> peers;
    for (qsizetype i = 0; i < l.size(); ++i) if (!among || among(l[i])) peers.append(i);
    const auto p = peers.indexOf(from), to = p + by;
    if (p >= 0 && to >= 0 && to < peers.size()) store.edit([&](QList<T> &x) { x.swapItemsAt(from, peers[to]); });
}

} // namespace amvon::setup
