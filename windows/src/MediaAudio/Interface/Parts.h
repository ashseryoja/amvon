#pragma once
#include "Core/SlideActions.h"
#include "MediaAudio/Engine/MediaEngine.h"
#include "MediaAudio/Pick.h"
#include <QColor>
#include <QQmlPropertyMap>
#include <QQuickItem>

namespace amvon::mediaui {

/// Values for fields of a page: read here, written through a function, which may correct what was typed. In QML: `map.volume`, and `map.volume = 0.5`.
class LiveMap : public QQmlPropertyMap {
    Q_OBJECT
public:
    explicit LiveMap(QObject *parent = nullptr) : QQmlPropertyMap(this, parent) {}
    void put(const QString &name, std::function<QVariant()> get, std::function<void(const QVariant &)> set = {}) { insert(name, get()); fields.insert(name, {std::move(get), std::move(set)}); }
    /// Reads everything again. Only what is different is told.
    void refresh() { for (auto i = fields.cbegin(); i != fields.cend(); ++i) { const auto v = i->get(); if (v != value(i.key())) insert(i.key(), v); } }
protected:
    QVariant updateValue(const QString &key, const QVariant &input) override
    {
        const auto i = fields.constFind(key);
        if (i == fields.constEnd()) return input;
        const auto f = *i;
        if (f.set) f.set(input);
        return f.get();
    }
private:
    struct One { std::function<QVariant()> get; std::function<void(const QVariant &)> set; };
    QHash<QString, One> fields;
};

/// A row of a menu as plain values. `MediaMenu.qml` draws the tree; the row that is chosen comes back by its number.
struct MenuLine {
    enum Kind { Command, Line, Head };
    /// Something that is asked before it is done: a question to agree to, or a name to type.
    struct Asks { QString title, detail, action, value; bool wantsName = false; std::function<void(const QString &)> then; };
    Kind kind = Command;
    QString title, symbol;
    std::function<void()> run;
    std::optional<Asks> asks;
    bool enabled = true, danger = false, checkable = false, checked = false;
    QList<MenuLine> items;

    MenuLine() = default;
    MenuLine(const QString &t, std::function<void()> f) : title(t), run(std::move(f)) {}
    static MenuLine line() { MenuLine r; r.kind = Line; return r; }
    static MenuLine head(const QString &t) { MenuLine r; r.kind = Head; r.title = t; return r; }
    static MenuLine menu(const QString &t, const QList<MenuLine> &l) { MenuLine r; r.title = t; r.items = l; r.enabled = !l.isEmpty(); return r; }
    /// Words that explain why there is nothing to choose.
    static MenuLine note(const QString &t) { MenuLine r; r.title = t; r.enabled = false; return r; }
    static MenuLine question(const QString &t, const QString &q, const QString &detail, const QString &action, std::function<void()> then) { MenuLine r; r.title = t; r.danger = true; r.asks = Asks{q, detail, action, {}, false, [then](const QString &) { then(); }}; return r; }
    static MenuLine name(const QString &t, const QString &q, const QString &value, std::function<void(const QString &)> then, const QString &action = QStringLiteral("Save")) { MenuLine r; r.title = t; r.asks = Asks{q, {}, action, value, true, std::move(then)}; return r; }
    MenuLine with(const QString &s) const { auto r = *this; r.symbol = s; return r; }
    MenuLine on(bool v) const { auto r = *this; r.checkable = true; r.checked = v; return r; }
    MenuLine when(bool v) const { auto r = *this; r.enabled = v; return r; }
    MenuLine asDanger() const { auto r = *this; r.danger = true; return r; }
};
using MenuLines = QList<MenuLine>;

// MARK: Words and signs
QString title(PlaybackMode m);
QString symbol(PlaybackMode m);
QString title(DJRules::Ending e);
QString symbol(DJRules::Ending e);
/// What such a playlist is for, when adding one, and what it does.
QString use(DJRules::Ending e);
QString explanation(DJRules::Ending e);
QString layerTitle(OutputLayer l);
/// "3 tracks", "1 track".
inline QString counted(qsizetype n, const QString &one, const QString &many) { return QString::number(n) + u' ' + (n == 1 ? one : many); }
/// How long it plays between its in and out points.
inline double playingTime(const MediaItem &i, double duration) { return std::max(0.0, std::min(i.outPoint.value_or(duration), duration) - i.inPoint); }
inline QString revealTitle() { return pick::revealTitle(); }
/// Folders of these playlists, in the order people expect.
QStringList foldersOf(const QList<MediaPlaylist> &l);
/// The size on the screen and what happens at the end, lying open in a menu: they are what is changed most, often a moment before the media is needed.
MenuLines mediaChoices(const MediaItem &m, bool inList, const std::function<void(const std::function<void(MediaItem &)> &)> &change);
/// The commands that make sense at a moment in a file, and how a chosen one is called.
MenuLines commandChoices(AppContext *c, const std::function<void(const std::optional<Command> &)> &choose);
QString title(AppContext *c, const Command *command);

/// [{value, title}] for a `Select` or `Segments`.
template<class T, class F> QVariantList choices(F title) { QVariantList r; for (const auto &[v, n] : json::Names<T>::list()) r.append(QVariantMap{{QStringLiteral("value"), QString::fromLatin1(n)}, {QStringLiteral("title"), title(v)}}); return r; }
template<class T> void put(LiveMap &m, const QString &name, std::function<T()> get, std::function<void(T)> set) { m.put(name, [get] { return QVariant(json::name(get())); }, [set](const QVariant &v) { if (const auto e = json::named<T>(v.toString())) set(*e); }); }

/// Thumbnail of a picture or video, drawn off the main thread once and kept.
class MediaThumb : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT
    /// A `MediaItem`.
    Q_PROPERTY(QVariant item READ item WRITE setItem NOTIFY itemChanged)
    Q_PROPERTY(bool hasPicture READ hasPicture NOTIFY pictureChanged)
    /// Round corners. They are part of the picture, so that they cost nothing while scrolling.
    Q_PROPERTY(qreal corner MEMBER corner NOTIFY itemChanged)
public:
    explicit MediaThumb(QQuickItem *parent = nullptr) : QQuickItem(parent) { setFlag(ItemHasContents); setClip(true); }
    QVariant item() const { return QVariant::fromValue(media); }
    void setItem(const QVariant &v);
    bool hasPicture() const { return !picture.isNull(); }
signals:
    void itemChanged();
    void pictureChanged();
protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
    void geometryChange(const QRectF &now, const QRectF &before) override { QQuickItem::geometryChange(now, before); update(); }
private:
    void look();
    void take(const QImage &i);
    MediaItem media;
    QImage picture;
    double corner = 0;
    /// The size the corners were made for.
    QSizeF made;
    int turn = 0;
    bool isNew = false;
    QMetaObject::Connection heard;
};

/// A running picture inside the interface: an input, or what the inspector plays.
class FeedView : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT
    /// The identifier of a video input. Shows it while it runs, and does not start it.
    Q_PROPERTY(QString input READ input WRITE setInput NOTIFY changed)
    Q_PROPERTY(bool isShown READ isShown NOTIFY changed)
public:
    explicit FeedView(QQuickItem *parent = nullptr);
    QString input() const { return id; }
    void setInput(const QString &i);
    bool isShown() const { return feed != nullptr; }
    void show(const std::shared_ptr<SurfaceFeed> &f);
signals:
    void changed();
private:
    void look();
    QString id;
    std::shared_ptr<SurfaceFeed> feed;
    QPointer<QQuickItem> picture;
};

} // namespace amvon::mediaui
