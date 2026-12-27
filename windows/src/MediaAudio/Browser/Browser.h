#pragma once
#include "MediaAudio/Engine/MediaEngine.h"
#include "PageScript.h"
#include "WebPage.h"
#include <QQuickItem>
#include <QTemporaryDir>

namespace amvon {

class PagePanel;

/// One web page inside the app. The operator works with it in the main window; on air it is a video input like any camera, so transitions, looks, clearing and recording need to know nothing about it.
/// Nobody hears or sees anything of it before that.
class Browser : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Media.browser is the one")
    Q_PROPERTY(QString address READ addressText NOTIFY addressChanged)
    /// The address without the parts nobody reads.
    Q_PROPERTY(QString shortAddress READ shortAddress NOTIFY addressChanged)
    Q_PROPERTY(bool isOpen READ isOpen NOTIFY isOpenChanged)
    Q_PROPERTY(bool isLoading READ isLoading NOTIFY loadingChanged)
    Q_PROPERTY(qreal progress READ progress NOTIFY loadingChanged)
    Q_PROPERTY(bool canGoBack READ canGoBack NOTIFY changed)
    Q_PROPERTY(bool canGoForward READ canGoForward NOTIFY changed)
    /// Why the last page did not open.
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
    /// This computer has no web engine.
    Q_PROPERTY(bool isMissing READ isMissing NOTIFY changed)
    Q_PROPERTY(bool hasVideo READ hasVideo NOTIFY changed)
    /// The operator listens before the page is on air.
    Q_PROPERTY(bool listens READ listens WRITE setListens NOTIFY changed)
    /// Show the whole page even when it has a video.
    Q_PROPERTY(bool wantsPage READ wantsPage WRITE setWantsPage NOTIFY changed)
    /// "off", "starting", "on" or "leaving"
    Q_PROPERTY(QString air READ airName NOTIFY airChanged)
    /// What people would see now, or see: the video alone.
    Q_PROPERTY(bool showsVideo READ showsVideo NOTIFY changed)
    /// The video is alone on the screens, so the page is not under the hands of the operator.
    Q_PROPERTY(bool isOnStage READ isOnStage NOTIFY airChanged)
    Q_PROPERTY(qreal volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(QVariantMap question READ questionMap NOTIFY questionChanged)
public:
    enum class Kind { Video, Page };
    enum class Air { Off, Starting, On, Leaving };
    explicit Browser(MediaEngine *e);
    ~Browser() override;

    QUrl address() const { return address_; }
    QString addressText() const { return address_.toString(QUrl::FullyEncoded); }
    QString shortAddress() const;
    const QString &title() const { return title_; }
    bool isOpen() const { return open_; }
    bool isLoading() const { return loading; }
    double progress() const { return progress_; }
    bool canGoBack() const { return back_; }
    bool canGoForward() const { return forward_; }
    const QString &problem() const { return problem_; }
    bool isMissing() const { return missing; }
    bool hasVideo() const { return hasVideo_; }
    bool listens() const { return listens_; }
    void setListens(bool on);
    bool wantsPage() const { return wantsPage_; }
    void setWantsPage(bool on);
    Air air() const { return air_; }
    QString airName() const { return air_ == Air::Off ? QStringLiteral("off") : air_ == Air::Starting ? QStringLiteral("starting") : air_ == Air::On ? QStringLiteral("on") : QStringLiteral("leaving"); }
    /// What is on air, or was last.
    Kind kind() const { return kind_; }
    Kind next() const { return hasVideo_ && !wantsPage_ ? Kind::Video : Kind::Page; }
    bool showsVideo() const { return next() == Kind::Video; }
    bool isOnStage() const { return air_ != Air::Off && kind_ == Kind::Video; }
    double volume() const { return volume_; }
    QVariantMap questionMap() const;

    /// Takes what was typed: an address opens, words are searched for. False when it is neither.
    Q_INVOKABLE bool go(const QString &typed);
    void open(const QUrl &u);
    /// The start page of "youtube" or "google".
    Q_INVOKABLE void openHome(const QString &search);
    Q_INVOKABLE void back();
    Q_INVOKABLE void forward();
    Q_INVOKABLE void reload();
    Q_INVOKABLE void stopLoading();
    /// Back to the empty start: nothing goes on loading or playing.
    Q_INVOKABLE void close();
    /// Larger, smaller or, with 0, the actual size.
    Q_INVOKABLE void zoom(int d);
    Q_INVOKABLE void openOutside();
    Q_INVOKABLE void copyAddress();
    Q_INVOKABLE void forgetEverything();
    Q_INVOKABLE void getEngine();
    Q_INVOKABLE void answer(bool ok, const QString &typed = {});
    /// The page gets what is typed from now on.
    Q_INVOKABLE void enter();
    Q_INVOKABLE void typeAddress() { setKeys(false); emit addressWanted(); }
    Q_INVOKABLE void toggle() { if (air_ == Air::Off) show(); else takeOff(); }

    /// Puts the page on the outputs. The picture is ready first, so nothing flashes.
    void show();
    void takeOff();
    void setVolume(double v);
    bool perform(const PlaybackAction &a);
    std::optional<pagescript::Report> video() const;
    /// The same page again, whatever else its address says.
    static bool isSame(const QUrl &a, const QUrl &b);

    /// The picture of the page for the operator.
    const std::shared_ptr<SurfaceFeed> picture;
    void attach(PagePanel *p);
    void detach(PagePanel *p);
    /// The place or size in the main window changed.
    void moved();
    WebPage *page() const { return page_.get(); }
    /// The page gets what is typed, or no longer.
    void setKeys(bool on);
    bool key(QKeyEvent &e);
    /// Shortcuts of the DJ panel, which come before all others. Set by the interface.
    std::function<bool(const KeyShortcut &s, bool isRepeat)> firstKeys;
    const QCursor &cursor() const { return cursor_; }
    /// The size the picture has or is going to have.
    QSize size() const { return size_; }
    /// The program ends.
    void finish();
signals:
    void changed();
    void isOpenChanged();
    void addressChanged();
    void loadingChanged();
    void airChanged();
    void volumeChanged();
    void questionChanged();
    void addressWanted();
    void cursorChanged();
private:
    /// Pictures come on another thread. Those for the outputs begin when everything is in its place.
    struct Film { std::mutex m; std::shared_ptr<SurfaceFeed> own, air; QVideoFrame last; qint64 count = 0; };
    using Answer = std::function<void(const QJsonValue &)>;
    using Then = std::function<void()>;
    bool wake();
    void connectPage();
    void told(const QJsonObject &o);
    void videoChanged();
    std::optional<pagescript::Report> main() const;
    void call(const QString &name, const QJsonValue &value = {}, const Answer &done = {});
    void callAll(const QString &name, const QJsonValue &value);
    void setAir(Air a);
    void setKind(Kind k) { if (k == kind_) return; kind_ = k; emit airChanged(); }
    void choiceChanged();
    void leave();
    void end();
    void begun(const QUrl &u);
    void arrange(Then done);
    void fill(int tries, Then done);
    void place();
    void film(std::function<void(bool)> done);
    void pauseMusic();
    void resumeMusic();
    void applySound();
    void report();
    bool isSeen() const;
    bool passOn(QKeyEvent &e);
    /// Later, unless something else began meanwhile.
    void later(int ms, Then f) { QTimer::singleShot(ms, this, [this, f = std::move(f), n = turn] { if (n == turn) f(); }); }

    MediaEngine *const engine;
    std::unique_ptr<WebPage> page_;
    const std::shared_ptr<Film> film_ = std::make_shared<Film>();
    QPointer<PagePanel> panel;
    QUrl address_, shownPage;
    QString title_, problem_, chosen;
    QCursor cursor_;
    QSize size_{960, 540}, wanted;
    double scale = 1, zoom_ = 1, progress_ = 0, volume_ = 1;
    bool open_ = false, loading = false, back_ = false, forward_ = false, missing = false, hasVideo_ = false, listens_ = false, wantsPage_ = false, resting = false, hasKeys = false, enters = false;
    Air air_ = Air::Off;
    Kind kind_ = Kind::Page;
    QHash<QString, pagescript::Report> reports;
    QHash<int, Answer> answers;
    int tickets = 0;
    /// Every time something new happens on air, so that what waited for the old state gives up.
    int turn = 0;
    std::shared_ptr<MediaPlayback> music;
    std::optional<WebPage::Question> question;
    std::unique_ptr<QTemporaryDir> passing;
    QTimer settle;
};

/// The page in the main window, under the hands of the operator.
class PagePanel : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(amvon::Browser *browser READ browser WRITE setBrowser NOTIFY browserChanged)
    /// Keys belong to the page while it is active: shortcuts treat it like a field words are typed into.
    Q_PROPERTY(int cursorPosition READ cursorPosition CONSTANT)
public:
    explicit PagePanel(QQuickItem *parent = nullptr);
    ~PagePanel() override;
    Browser *browser() const { return browser_; }
    void setBrowser(Browser *b);
    int cursorPosition() const { return 0; }
    bool isSeen(bool anyWindow) const;
    double ratio() const;
signals:
    void browserChanged();
protected:
    void itemChange(ItemChange c, const ItemChangeData &d) override;
    void geometryChange(const QRectF &now, const QRectF &before) override;
    void mousePressEvent(QMouseEvent *e) override { mouse(e); forceActiveFocus(Qt::MouseFocusReason); }
    void mouseReleaseEvent(QMouseEvent *e) override { mouse(e); }
    void mouseMoveEvent(QMouseEvent *e) override { mouse(e); }
    void mouseDoubleClickEvent(QMouseEvent *e) override { mouse(e); }
    void hoverMoveEvent(QHoverEvent *e) override;
    void hoverLeaveEvent(QHoverEvent *) override;
    void wheelEvent(QWheelEvent *e) override;
    void focusInEvent(QFocusEvent *) override;
    void keyPressEvent(QKeyEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;
private:
    void mouse(QMouseEvent *e);
    void watch(QQuickWindow *w);
    QPointer<Browser> browser_;
    QPointer<QQuickItem> picture;
    QPointer<QQuickWindow> watched;
};

} // namespace amvon
