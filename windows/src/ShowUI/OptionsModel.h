#pragma once
#include "Core/Feature.h"
#include "Options.h"
#include "Render/Fields.h"

namespace amvon {

/// The options of this workspace, kept in its settings, and the screen the operator looks at. In QML: `Show.options`.
class OptionsModel : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QString style READ style WRITE setStyle NOTIFY changed)
    Q_PROPERTY(qreal size READ size WRITE setSize NOTIFY changed)
    Q_PROPERTY(bool usesTheme READ usesTheme WRITE setUsesTheme NOTIFY changed)
    Q_PROPERTY(bool showsMedia READ showsMedia WRITE setShowsMedia NOTIFY changed)
    Q_PROPERTY(bool clickShows READ clickShows WRITE setClickShows NOTIFY changed)
    Q_PROPERTY(bool continuesPlaylist READ continuesPlaylist WRITE setContinuesPlaylist NOTIFY changed)
    Q_PROPERTY(bool updatesLive READ updatesLive WRITE setUpdatesLive NOTIFY changed)
    Q_PROPERTY(QSizeF slideSize READ slideSize WRITE setSlideSize NOTIFY changed)
    /// Between slides: {kind, duration}, as `TransitionFields` takes it.
    Q_PROPERTY(QVariantMap transition READ transition WRITE setTransition NOTIFY changed)
    Q_PROPERTY(qreal sourcesHeight READ sourcesHeight WRITE setSourcesHeight NOTIFY changed)
    /// [{id, name, aspect}] of the audience screens, and the one the operator looks at.
    Q_PROPERTY(QVariantList screens READ screenList NOTIFY screensChanged)
    Q_PROPERTY(QVariantMap screen READ screen NOTIFY screensChanged)
public:
    explicit OptionsModel(AppContext *c, QObject *parent = nullptr);

    const ShowOptions &now() const { return store.items().first(); }
    template<class F> void change(F f) { auto o = now(); f(o); put(o); }
    /// Writes what is not on disk yet.
    void finish() { store.flush(); }

    QString style() const { return json::name(now().style); }
    void setStyle(const QString &s) { if (const auto v = json::named<ShowOptions::Style>(s)) change([&](auto &o) { o.style = *v; }); }
    qreal size() const { return now().size; }
    void setSize(qreal v) { change([&](auto &o) { o.size = qBound(ShowOptions::smallest, double(v), ShowOptions::biggest); }); }
    bool usesTheme() const { return now().usesTheme; }
    void setUsesTheme(bool v) { change([&](auto &o) { o.usesTheme = v; }); }
    bool showsMedia() const { return now().showsMedia; }
    void setShowsMedia(bool v) { change([&](auto &o) { o.showsMedia = v; }); }
    bool clickShows() const { return now().clickShows; }
    void setClickShows(bool v) { change([&](auto &o) { o.clickShows = v; }); }
    bool continuesPlaylist() const { return now().continuesPlaylist; }
    void setContinuesPlaylist(bool v) { change([&](auto &o) { o.continuesPlaylist = v; }); }
    bool updatesLive() const { return now().updatesLive; }
    void setUpdatesLive(bool v) { change([&](auto &o) { o.updatesLive = v; }); }
    QSizeF slideSize() const { return now().slideSize.size(); }
    void setSlideSize(const QSizeF &s) { change([&](auto &o) { o.slideSize = {s.width(), s.height()}; }); }
    QVariantMap transition() const { return transitions::map(now().transition); }
    void setTransition(const QVariantMap &v) { change([&](auto &o) { o.transition = transitions::read(v, o.transition); }); }
    qreal sourcesHeight() const { return now().sourcesHeight; }
    void setSourcesHeight(qreal v) { change([&](auto &o) { o.sourcesHeight = v; }); }

    /// The audience screen whose picture and theme the operator looks at.
    std::optional<QUuid> previewScreen() const;
    QVariantList screenList() const;
    QVariantMap screen() const;
signals:
    void changed();
    void screensChanged();
    /// Slides are drawn in another style from now on, or with their backgrounds.
    void styleWanted();
    void mediaWanted();
private:
    void put(const ShowOptions &o);
    AppContext *context;
    Store<ShowOptions> store;
};

} // namespace amvon
