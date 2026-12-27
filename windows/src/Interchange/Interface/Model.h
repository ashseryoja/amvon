#pragma once
#include "Core/Feature.h"
#include "Core/Store.h"
#include "Interchange/Bible/BibleShelf.h"
#include "Interchange/Settings.h"
#include "Job.h"
#include <QDateTime>
#include <qqmlregistration.h>

class QQmlEngine;
class QJSEngine;

namespace amvon {

class BibleModel;

/// State shared by the windows, menus and settings of this module. In QML: `Interchange`.
class InterchangeModel : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Interchange)
    QML_SINGLETON
    /// The settings under the names they have in the file, for example `options.scripture.numbers`. Change them with `set`.
    Q_PROPERTY(QVariantMap options READ optionMap NOTIFY optionsChanged)
    /// [{name, slides: [{id, name}]}]
    Q_PROPERTY(QVariantList themes READ themes NOTIFY themesChanged)
    /// Libraries new presentations may go into, and the one they go into now.
    Q_PROPERTY(QStringList libraries READ libraries NOTIFY librariesChanged)
    Q_PROPERTY(QString library READ library NOTIFY librariesChanged)
    /// The first screen for the audience: {id, name, aspect}.
    Q_PROPERTY(QVariantMap screen READ screen NOTIFY screenChanged)
public:
    InterchangeModel(AppContext *context, QObject *parent = nullptr);
    ~InterchangeModel() override;
    static InterchangeModel *instance();
    static InterchangeModel *create(QQmlEngine *, QJSEngine *);

    AppContext *const context;
    Store<InterchangeSettings> settings;
    BibleShelf shelf;
    std::unique_ptr<BibleModel> bible;
    Workspace &ws() const { return *context->workspace(); }

    const InterchangeSettings &options() const { return settings.items().first(); }
    template<class F> void change(F f) { InterchangeSettings s = options(); f(s); settings.set({s}); }
    QVariantMap optionMap() const;
    /// `set("scripture.numbers", true)`. Nothing takes a choice back that may be left open.
    Q_INVOKABLE void set(const QString &path, const QVariant &value);

    QStringList libraries() const;
    QString library() const;
    QVariantMap screen() const;
    /// The way this computer writes a shortcut: `keys("Ctrl+Shift+A")`.
    Q_INVOKABLE QString keys(const QString &shortcut) const;
    /// 31102 → “31,102”.
    Q_INVOKABLE QString counted(int n) const;
    /// The slide of a theme the main screen uses in the live Look.
    std::optional<ThemeReference> lookTheme() const;
    /// The slide of a theme. Its file is read again only when it was changed, because the Bible page asks for it with every verse.
    std::optional<ProSlide> themeSlide(const std::optional<ThemeReference> &r) const;
    QVariantList themes() const { return themeList; }
    /// Reads the names of the themes once a page wants them.
    Q_INVOKABLE void loadThemes();
    /// How a chosen style is called: “Theme · Slide”. “Plain” without one.
    Q_INVOKABLE QString themeTitle(const QVariant &reference) const;
    /// For a menu: chooses a slide of a theme for the setting at `path`, or none.
    Q_INVOKABLE void setTheme(const QString &path, const QString &theme, const QString &slide);
    Q_INVOKABLE void openInShow(const QString &path);
signals:
    void optionsChanged();
    void themesChanged();
    void librariesChanged();
    void screenChanged();
private:
    QVariantList themeList;
    struct KeptTheme { ThemeReference reference; QDateTime date; qint64 size = -1; std::optional<ProSlide> slide; };
    mutable QList<KeptTheme> kept;
};

/// For development and snapshots: `--page <id>` and `--query <text, file or folder>` open a page in a given state, `--run` also presses its main button.
namespace launch {
bool runs();
QString option(const char *name);
}

} // namespace amvon
