#pragma once
#include <QCursor>
#include <QImage>
#include <QJsonObject>
#include <QKeyEvent>
#include <QObject>
#include <QUrl>
#include <QVideoFrame>
#include <functional>
#include <memory>

class QWindow;

namespace amvon {

/// A page of the web engine this computer has. It lies in no window: it is drawn into pictures, and these go to the operator and to the outputs alike.
/// On Windows this is WebView2, the engine of Microsoft Edge. The one for the Mac only serves development.
class WebPage : public QObject {
    Q_OBJECT
public:
    /// A page asks something. It waits until `answer` was called.
    struct Question { enum class Kind { Tell, Confirm, Type }; Kind kind = Kind::Tell; QString site, words, preset; std::function<void(bool ok, const QString &typed)> answer; };
    struct Options {
        /// Where sign-ins and cookies are kept.
        QString folder;
        /// Runs in every frame before anything of the page does.
        QString script;
        /// Checks open pages made from files.
        bool allowsFiles = false;
        /// No sound at all, whatever happens.
        bool isSilent = false;
    };
    /// Nothing when this computer has no web engine. One that does not start says so later with `broke`.
    static std::unique_ptr<WebPage> make(const Options &o);
    static bool isInstalled();

    virtual void load(const QUrl &u) = 0;
    virtual void back() = 0;
    virtual void forward() = 0;
    virtual void reload() = 0;
    virtual void stop() = 0;
    virtual void zoom(double factor) = 0;
    /// In pixels of the picture; the page counts `scale` of them as one.
    virtual void resize(const QSize &pixels, double scale) = 0;
    /// The window the operator sees it in, and where. Lists, menus and input methods of the page open there.
    virtual void place(QWindow *w, const QPoint &pixels) = 0;
    /// Draws and sends pictures. Otherwise it sleeps.
    virtual void setAwake(bool on) = 0;
    virtual void setMuted(bool on) = 0;
    virtual void run(const QString &script) = 0;
    /// Removes cookies, sign-ins and everything that was stored.
    virtual void forget(std::function<void()> done) = 0;

    /// Positions in pixels of the picture.
    virtual void mouse(QEvent::Type t, const QPointF &at, Qt::MouseButton b, Qt::MouseButtons all, Qt::KeyboardModifiers m) = 0;
    virtual void wheel(const QPointF &at, const QPoint &delta, Qt::MouseButtons all, Qt::KeyboardModifiers m) = 0;
    virtual void leave() = 0;
    /// Keys go to the page, or back to the window.
    virtual void focus(bool on) = 0;
    /// Asked first about every key with Ctrl or Alt and every function key while the page has the keys. True: it was used.
    std::function<bool(QKeyEvent &)> onKey;

    static bool mayOpen(const QUrl &u, bool allowsFiles) { static const QStringList l{QStringLiteral("http"), QStringLiteral("https"), QStringLiteral("about"), QStringLiteral("blob"), QStringLiteral("data")}; return l.contains(u.scheme().toLower()) || (allowsFiles && u.isLocalFile()); }
signals:
    void addressChanged(const QUrl &u);
    void titleChanged(const QString &t);
    void loadingChanged(bool on);
    /// 0 to 1.
    void progressChanged(double p);
    void historyChanged(bool canGoBack, bool canGoForward);
    /// Another page has taken the place of the old one.
    void begun(const QUrl &u);
    void failed(const QUrl &u, const QString &why);
    /// Words of the script.
    void told(const QJsonObject &o);
    /// A link leads to something that is no page.
    void fileOffered();
    void asked(const amvon::WebPage::Question &q);
    void cursorChanged(const QCursor &c);
    /// The engine itself failed: the page is gone. A new `WebPage` is needed when `isOver`.
    void crashed(bool isOver);
    /// The engine is there but does not start.
    void broke(const QString &why);
    /// Clicked: it has the keys now.
    void focused();
    /// A new picture, on any thread.
    void drawn(const QVideoFrame &f);
};

} // namespace amvon
