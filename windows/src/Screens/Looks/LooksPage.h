#pragma once
#include "Core/Menu.h"
#include "Render/OutputView.h"
#include "Screens/Setup/Rows.h"
#include "ThemeFit.h"
#include <QPointer>
#include <QTimer>

namespace amvon::setup {

class ScreensModel;

/// The page “Looks” and the menu of Looks in the bar: the Look on air, the saved ones, and what each audience screen shows.
class LooksPage : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    /// Saved Looks: {id, name, selected, live}
    Q_PROPERTY(amvon::setup::Rows *presets READ presets CONSTANT)
    /// Audience screens in the chosen Look: {id, name, aspect, mask, theme, timers, props, announcements, slide, media, videoInput}
    Q_PROPERTY(amvon::setup::Rows *columns READ columns CONSTANT)
    /// Advice about common styles: {text, symbol, tone, screen, canShow, canShrink}. `tone`: warn, good, quiet.
    Q_PROPERTY(amvon::setup::Rows *checks READ checks CONSTANT)
    Q_PROPERTY(QString checksTitle READ checksTitle NOTIFY checked)
    /// The one on air: {name, edited, onAir}
    Q_PROPERTY(QVariantMap live READ live NOTIFY changed)
    /// The chosen one: {id, name, isLive, edited, canUndo, canDelete, transition: {kind, duration}}
    Q_PROPERTY(QVariantMap look READ look NOTIFY changed)
    /// For the pictures of the screens; nothing while the page is on the Look on air.
    Q_PROPERTY(QVariant shown READ shown NOTIFY changed)
    /// Set while the page can be seen: advice is worked out only then.
    Q_PROPERTY(bool active MEMBER isActive NOTIFY activeChanged)
public:
    explicit LooksPage(ScreensModel *model);
    Rows *presets() { return &presetRows; }
    Rows *columns() { return &columnRows; }
    Rows *checks() { return &checkRows; }
    QString checksTitle() const { return song.isEmpty() ? QStringLiteral("Text style") : QStringLiteral("Text style with “%1”").arg(song); }
    QVariantMap live() const { return liveMap; }
    QVariantMap look() const { return lookMap; }
    QVariant shown() const { return picture; }

    /// The Look on air when `id` is empty.
    Q_INVOKABLE void choose(const QString &id);
    Q_INVOKABLE void rename(const QString &name);
    Q_INVOKABLE void create();
    /// The Look with this identifier goes away: another one is chosen in its place.
    void leave(const QUuid &id);
    Q_INVOKABLE void makeLive();
    Q_INVOKABLE void save();
    Q_INVOKABLE void saveAs(const QString &name);
    Q_INVOKABLE void undo();
    /// Shows a layer on a screen or hides it. `layer`: a role of `columns`.
    Q_INVOKABLE void toggle(const QString &screen, const QString &layer);
    Q_INVOKABLE void setTransition(const QVariantMap &transition);
    /// Themes are read again whenever the page appears or a menu of them opens.
    Q_INVOKABLE void readThemes();
    // Advice
    Q_INVOKABLE void checkNow();
    /// [{slide, title, words, detail}] for the slides that are cut off on a screen.
    Q_INVOKABLE QVariantList overflows(const QString &screen) const;
    Q_INVOKABLE void shrink(const QString &screen);

    bool isLive() const;
    LookSpec chosen() const;
signals:
    void changed();
    void checked();
    void activeChanged();
    void askName(const QString &suggestion);
    void failed(const QString &title, const QString &text);
private:
    struct Result { QUuid screen; QString name; ThemeReference ref; std::optional<ProSlide> theme; QList<themefit::Outside> outside; QList<themefit::Overflow> overflows; };
    struct Theme { QString name; QList<std::pair<QString, QString>> slides; };
    void refresh();
    void addMenus();
    MenuRows lookMenu(const QUuid &id) const;
    void edit(const std::function<void(LookSpec &)> &change, const QString &what = {});
    void editScreen(const QString &screen, const std::function<void(LookSpec::Screen &)> &change);
    QString themeTitle(const std::optional<ThemeReference> &t) const;
    void checkSoon(int wait);
    void follow();
    void show(const QList<Result> &found);
    QList<ScreenSpec> audience() const;
    ScreensModel *model;
    Rows presetRows, columnRows, checkRows;
    QVariantMap liveMap, lookMap;
    QVariant picture;
    QUuid saved;                            ///< null: the Look on air
    QList<Theme> themes;
    bool isActive = false;
    QTimer pause;
    int generation = 0;
    QStringList asked;                      ///< what the last advice was about
    QString song;
    QList<Result> results;
    QMetaObject::Connection document;
};

/// A screen as another Look would show it: `LookPreview { screenID: …; look: Setup.looks.shown }`.
class LookPreview : public OutputView {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariant look READ look WRITE setLookValue NOTIFY lookChanged)
public:
    using OutputView::OutputView;
    QVariant look() const { return value; }
    void setLookValue(const QVariant &v)
    {
        if (v.isValid() == value.isValid() && (!v.isValid() || v.value<LookSpec>() == value.value<LookSpec>())) return;
        value = v;
        setLook(v.isValid() ? std::optional(v.value<LookSpec>()) : std::nullopt);
        emit lookChanged();
    }
signals:
    void lookChanged();
private:
    QVariant value;
};

} // namespace amvon::setup
