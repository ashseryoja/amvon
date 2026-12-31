#pragma once
#include "Core/Models.h"
#include <QImage>
#include <QPointer>
#include <QQuickItem>
#include <QThreadPool>
#include <QTimer>
#include <functional>
#include <memory>
#include <qqmlregistration.h>

namespace amvon {

/// A picture of one slide. `SlideThumbnail { slide: model.slide; radius: 6 }`: drawn off the main thread and kept until the slide changes.
/// Models hand slides on as they are: `QVariant::fromValue(ProSlide)`. A slide without a background of its own is seen through; put it on black where people expect the screen.
/// Hundreds may be asked for at once: a few threads draw them, those in sight first, those scrolled past not at all.
class SlideThumbnail : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariant slide READ slide WRITE setSlide NOTIFY slideChanged)
    /// Puts the slide into the common style of a screen first: the identifier of an audience screen, or "" for the slide as it is in the file.
    Q_PROPERTY(QString screenID READ screenID WRITE setScreenID NOTIFY slideChanged)
    /// With `screenID`: words of any length, as Bible verses are. They get smaller until they fit, and wear the look of the verses if there is one.
    Q_PROPERTY(bool verses READ isVerses WRITE setVerses NOTIFY slideChanged)
    /// Shows what timers say now, and follows them.
    Q_PROPERTY(bool live READ live WRITE setLive NOTIFY slideChanged)
    Q_PROPERTY(qreal radius READ radius WRITE setRadius NOTIFY radiusChanged)
    /// False until there is something to see.
    Q_PROPERTY(bool ready READ isReady NOTIFY readyChanged)
public:
    explicit SlideThumbnail(QQuickItem *parent = nullptr);
    ~SlideThumbnail() override;
    QVariant slide() const;
    void setSlide(const QVariant &v);
    const QString &screenID() const { return screen; }
    void setScreenID(const QString &v);
    bool isVerses() const { return fits; }
    void setVerses(bool v);
    bool live() const { return isLive; }
    void setLive(bool v);
    qreal radius() const { return round; }
    void setRadius(qreal v);
    bool isReady() const { return !picture.isNull(); }
signals:
    void slideChanged();
    void radiusChanged();
    void readyChanged();
protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
    void geometryChange(const QRectF &now, const QRectF &before) override;
    void itemChange(ItemChange change, const ItemChangeData &data) override;
    void updatePolish() override;
private:
    friend class Thumbnails;
    void ask() { isAsked = true; polish(); }
    void follow();
    void show(const QImage &i, quint64 of);
    void drop();
    std::optional<ProSlide> current;
    QString screen;
    bool fits = false, isLive = false, isAsked = false, isNew = false;
    qreal round = 0;
    QImage picture;
    quint64 shown = 0, wanted = 0; ///< contents of the picture there is, and of the one that is to come
    QString subject, next; ///< the slides these belong to
    QTimer still, patience;
    QStringList said;
    QList<QMetaObject::Connection> ears;
};

/// The threads that draw pictures of slides, and the pictures they made. Everything here is for the main thread.
class Thumbnails : public QObject {
    Q_OBJECT
public:
    struct Key {
        quint64 slide = 0, check = 0; ///< contents, with style and time
        QSize size;
        bool operator==(const Key &) const = default;
        friend size_t qHash(const Key &k, size_t seed = 0) { return qHashMulti(seed, k.slide, k.size.width(), k.size.height()); }
    };
    static Thumbnails *shared();
    QImage ready(const Key &k);
    /// The same contents in another size, the closest there is.
    QImage similar(const Key &k);
    /// `who` gets the picture as soon as it is drawn, unless it wants another by then. `keeps`: others may want it too.
    void want(SlideThumbnail *who, const Key &k, std::function<QImage()> draw, bool keeps);
    void forget(const SlideThumbnail *who);
    void clear();
    /// Looks in the background whether files of pictures were replaced, and has everything drawn again if so. By itself whenever the program comes to the front: that is when others may have changed them.
    void lookAgain();
    qint64 bytes() const { return sum; }
    /// For tests: pictures drawn since the start, and wishes not yet begun.
    int drawn() const { return made; }
    int waiting() const { return int(jobs.size()); }
    bool isBusy() const { return !jobs.isEmpty() || !running.isEmpty(); }
    static constexpr qint64 limit = 96 << 20;
signals:
    /// Every picture of a slide drawn before may be out of date, here and elsewhere.
    void replaced();
private:
    friend class SlideThumbnail;
    struct Kept { QImage image; quint64 used = 0; };
    struct Job { Key key; std::function<QImage()> draw; bool keeps = true; QList<QPointer<SlideThumbnail>> who; double rank = 0; quint64 number = 0; };
    Thumbnails();
    void next();
    void keep(const Key &k, const QImage &i);
    QHash<Key, Kept> pictures;
    QHash<quint64, QList<QSize>> sizes;
    QList<Job> jobs, running;
    qint64 sum = 0;
    quint64 clock = 0;
    int made = 0;
    double ranked = -1;
    /// How often files were replaced: pictures drawn before that are other ones.
    quint64 turn = 0;
    bool isLooking = false;
    std::unique_ptr<QThreadPool> pool;
};

} // namespace amvon
