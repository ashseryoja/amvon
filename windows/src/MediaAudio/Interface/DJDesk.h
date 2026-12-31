#pragma once
#include "Bin.h"
#include "MediaAudio/Engine/DJKeys.h"

namespace amvon::mediaui {

/// What the DJ panel shows, and what its menus do.
class DJDesk : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    /// All playlists as large buttons.
    Q_PROPERTY(amvon::RowList *pads READ pads CONSTANT)
    /// The playlist whose tracks are open, and whether its rules are shown instead.
    Q_PROPERTY(QString open READ open NOTIFY openChanged)
    Q_PROPERTY(QString openName READ openName NOTIFY changed)
    Q_PROPERTY(bool showsRules READ showsRules WRITE setShowsRules NOTIFY openChanged)
    Q_PROPERTY(amvon::mediaui::Bin *tracks READ trackBin CONSTANT)
    /// The rules of the open playlist: every one can be set.
    Q_PROPERTY(QObject *rules READ rulesMap CONSTANT)
    /// [{value, title, symbol, use, explanation}]
    Q_PROPERTY(QVariantList endings READ endings CONSTANT)
    /// What a new playlist most likely is for.
    Q_PROPERTY(QString suggested READ suggested NOTIFY changed)
    /// Everything with a shortcut: [{id, title, value, isAction}]
    Q_PROPERTY(QVariantList shortcuts READ shortcuts NOTIFY changed)
    /// The track that plays, and the one that waits.
    Q_PROPERTY(QString waiting READ waiting NOTIFY playingChanged)
    /// A playlist of the DJ plays now.
    Q_PROPERTY(bool isOn READ isOn NOTIFY playingChanged)
public:
    explicit DJDesk(MediaEngine *e);
    MediaEngine *const engine;
    DJKeys keys;
    Bin bin;

    RowList *pads() { return &padRows; }
    QString open() const { return shown.isNull() ? QString() : text(shown); }
    QString openName() const { const auto *p = playlist(); return p ? p->name : QString(); }
    bool showsRules() const { return rulesOpen; }
    void setShowsRules(bool v) { if (v == rulesOpen) return; rulesOpen = v; emit openChanged(); }
    Bin *trackBin() { return &bin; }
    QObject *rulesMap() { return &rules; }
    static QVariantList endings();
    QString suggested() const;
    QVariantList shortcuts() const;
    bool isOn() const { return !engine->dj.current().isNull(); }
    QString waiting() const { return engine->dj.held() ? text(engine->dj.held()->playback->item().id) : QString(); }

    Q_INVOKABLE void show(const QString &id) { showPlaylist(QUuid(id)); }
    void showPlaylist(const QUuid &id);
    /// Adds a playlist with a free key and opens it.
    Q_INVOKABLE void addPlaylist(const QString &name, const QString &ending) { showPlaylist(add(name, json::named<DJRules::Ending>(ending).value_or(DJRules::Ending::Next))); }
    QUuid add(const QString &name, DJRules::Ending ending);
    Q_INVOKABLE void rename(const QString &name);
    /// Asks first, wherever it is called from.
    MenuRow deleting(const QUuid &id);
    Q_INVOKABLE void press(const QString &id) { engine->context->commands()->run(Command::playlist(QUuid(id), Command::PlaylistCommand::Press)); }
    /// "next" or "stop"
    Q_INVOKABLE void perform(const QString &action) { for (const auto a : DJKeys::actions()) if (DJKeys::key(a) == action) keys.perform(a); }
    Q_INVOKABLE QString keyOf(const QString &action) const { for (const auto a : DJKeys::actions()) if (DJKeys::key(a) == action) if (const auto s = keys.shortcut(a)) return s->title(); return {}; }
    /// What has this shortcut already.
    Q_INVOKABLE QString user(const QVariant &shortcut, const QString &except) const;
    Q_INVOKABLE void setShortcut(const QString &id, const QVariant &shortcut);
    Q_INVOKABLE void pickQLab();
    void importQLab(const QString &path);
    MenuRows menu(const QString &name, const QUuid &id);
signals:
    void changed();
    void openChanged();
    void playingChanged();
    /// The small window for a new playlist should open.
    void newPlaylist();
private:
    const MediaPlaylist *playlist() const { return engine->library.playlist(shown); }
    void reload();
    void define();
    void change(const std::function<void(MediaPlaylist &)> &f, const QString &name = QStringLiteral("Change rules")) { if (!shown.isNull()) engine->library.changePlaylist(shown, f, name); }
    RowList padRows;
    LiveMap rules;
    QUuid shown;
    bool rulesOpen = false;
};

} // namespace amvon::mediaui
