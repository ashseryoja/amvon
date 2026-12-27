#include "Pages.h"
#include "MediaAudio/Browser/Browser.h"
#include "MediaAudio/Browser/WebPage.h"
#include <QTcpServer>

using namespace amvon;
using namespace amvon::tests;
using Air = Browser::Air;
using Kind = MediaItem::Kind;

/// Pages made on the spot, shown the way they reach the outputs. On Windows this goes through the real WebView2.
class BrowserTests : public QObject {
    Q_OBJECT
    std::unique_ptr<Pages> p;
    Browser *web = nullptr;
    Bench &b() { return p->b; }
    static void put(const QString &path, const QString &words) { QDir().mkpath(QFileInfo(path).path()); QFile f(path); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(words.toUtf8()); }
    /// A blue page with a small red video deep inside boxes that would trap it.
    QUrl site(const QString &name = "page.html", double seconds = 8, bool framed = false, const QString &attributes = "autoplay loop muted")
    {
        const QString video = b().clip("clip-" + name + ".mp4", seconds, QColor(230, 20, 20), true);
        const QString inner = QStringLiteral("<body style='margin:0;background:#0000ff'><div style='height:56px;background:#0000ff'></div><div style='position:relative;overflow-x:clip;width:320px;height:120px'><div style='position:absolute;width:100%;height:100%'>"
                                             "<div style='position:relative;overflow:hidden;width:100%;height:100%;z-index:0;border-radius:12px'><div style='translate:9px;transform:scale(1);filter:opacity(1);backdrop-filter:blur(1px);contain:paint'>"
                                             "<video id=v src='%1' width=320 height=180 %2></video></div></div></div></div><p id=n>0</p><script>let n=0;setInterval(()=>{document.getElementById('n').textContent=++n},50)</script></body>").arg(QFileInfo(video).fileName(), attributes);
        if (framed) {
            put(b().file("inner.html"), inner);
            put(b().file(name), QStringLiteral("<title>Outer</title><body style='margin:0;background:#0000ff'><div style='transform:scale(1)'><iframe src='inner.html' style='width:400px;height:300px;border:0'></iframe></div></body>"));
        } else put(b().file(name), QStringLiteral("<title>Test page</title>") + inner);
        return QUrl::fromLocalFile(b().file(name));
    }
    QColor at(double x, double y)
    {
        const auto s = b().engine->session(MediaEngine::browserID);
        const QImage i = s ? s->feed->shown() : QImage();
        return i.isNull() ? QColor() : i.pixelColor(std::min(i.width() - 1, int(x * i.width())), std::min(i.height() - 1, int(y * i.height())));
    }
    bool isRed(double x, double y) { const auto c = at(x, y); return c.redF() > 0.7 && c.blueF() < 0.3; }
    bool isBlue(double x, double y) { const auto c = at(x, y); return c.blueF() > 0.7 && c.redF() < 0.35; }
    bool wait(const std::function<bool()> &f, double s = 8) { return soon([&] { p->draw(); return f(); }, s); }
    void pause(int ms) { QElapsedTimer t; t.start(); while (t.elapsed() < ms) p->settle(10); }
    /// The engine takes its time when it starts for the first time on a computer.
    bool opened(const QUrl &u)
    {
        web->open(u);
        if (wait([&] { return web->hasVideo() && web->video() && !web->video()->isPaused; }, 30)) return true;
        const QImage i = web->picture->shown();
        qWarning() << "no video:" << web->problem() << web->title() << "loading" << web->isLoading() << "picture" << i.size() << (i.isNull() ? QColor() : i.pixelColor(i.width() / 2, 10));
        return false;
    }
    bool onAir() { web->show(); return wait([&] { return web->air() == Air::On; }); }
    bool isOn() { return b().live.videoInput() == std::optional(MediaEngine::browserID); }
private slots:
    void init()
    {
        static const QByteArrayList without{"whatIsTyped", "theStart"};
        if (!without.contains(QByteArray(QTest::currentTestFunction())) && !WebPage::isInstalled()) QSKIP("This computer has no WebView2 Runtime");
        p = std::make_unique<Pages>();
        web = b().engine->browser.get();
        p->open("BrowserPage", {900, 500});
    }
    void cleanup() { if (!p) return; const auto l = p->warnings; p.reset(); QCOMPARE(l.join(u'\n'), QString()); }

    void whatIsTyped()
    {
        const auto a = [](const QString &s, WebSearch w = WebSearch::YouTube) { const auto u = web::url(w, s); return u ? u->toString(QUrl::FullyEncoded) : QString("-"); };
        QCOMPARE(a("youtube.com/watch?v=abc"), "https://youtube.com/watch?v=abc"); QCOMPARE(a("  https://example.org/a"), "https://example.org/a");
        QCOMPARE(a("http://example.org"), "http://example.org"); QCOMPARE(a("localhost:3000/x"), "http://localhost:3000/x"); QCOMPARE(a("192.168.1.20:8080"), "http://192.168.1.20:8080");
        QCOMPARE(a("some words"), "https://www.youtube.com/results?search_query=some%20words"); QCOMPARE(a("word"), "https://www.youtube.com/results?search_query=word");
        QCOMPARE(a("1 + 1 = 2 & more", WebSearch::Google), "https://www.google.com/search?q=1%20%2B%201%20%3D%202%20%26%20more");
        QVERIFY(a("Part 1: the start").contains("search_query") && a("3.14").contains("search_query"));
        for (const char *s : {"", "   ", "file:///etc/hosts", "javascript:alert(1)", "https://"}) QCOMPARE(a(s), "-");
    }
    void theStart()
    {
        p->shot("browser-start");
        QVERIFY(p->says("Search or type an address above. People see and hear nothing of it until you press “Show on screen”."));
        QVERIFY(p->has("YouTube") && p->has("Show on screen"));
        web->show();
        QVERIFY(web->air() == Air::Off && b().engine->notice());
    }
    void aVideoFillsTheScreen_data() { QTest::addColumn<bool>("framed"); QTest::newRow("in the page") << false; QTest::newRow("in a frame") << true; }
    void aVideoFillsTheScreen()
    {
        QFETCH(bool, framed);
        QVERIFY(opened(site("page.html", 8, framed)));
        QVERIFY(!isOn() && web->air() == Air::Off);
        QCOMPARE(web->shortAddress().isEmpty(), false);
        const auto bg = b().item(b().clip("bg.mp4", 6, QColor(20, 200, 20)));
        b().bin({bg}); b().engine->play(bg);
        ProSlide s; s.setSize(ProSize(1920, 1080));
        LiveSlide words; words.cueID = "x"; words.slide = s;
        b().live.setSlide(words);
        QVERIFY(onAir());
        QVERIFY2(isOn() && !b().live.slide() && b().live.media(), "it takes the place of the words, the background waits below");
        QVERIFY(web->isOnStage());
        QVERIFY2(wait([&] { return isRed(0.5, 0.5) && isRed(0.03, 0.03) && isRed(0.97, 0.97); }), "nothing of the page is left around it");
        p->settle(300);
        p->shot(framed ? "browser-frame" : "browser-video");
        auto &lane = b().engine->web;
        QVERIFY(wait([&] { return lane.isShown() && lane.hasLength() && lane.isPlaying() && b().live.videoRemaining(); }));
        using K = PlaybackAction::Kind;
        b().engine->perform({K::Pause}, OutputLayer::VideoInput); QVERIFY(wait([&] { return lane.isPaused(); }));
        b().engine->perform({K::Seek, 3}, OutputLayer::VideoInput); QVERIFY(wait([&] { return std::abs(lane.position() - 3) < 0.1; }));
        b().engine->perform({K::Toggle}, OutputLayer::VideoInput); QVERIFY(wait([&] { return lane.isPlaying() && lane.position() > 3.2; }));
        b().context->commands()->run(Command::clear(OutputLayer::VideoInput));
        QVERIFY(!isOn() && !lane.isShown());
        QVERIFY(wait([&] { return web->air() == Air::Off; }));
        QVERIFY(wait([&] { return !b().engine->session(MediaEngine::browserID); }));
        QVERIFY(b().engine->picture() && b().engine->picture()->isPlaying());
        QVERIFY2(wait([&] { return web->video() && web->video()->isPaused; }), "it does not go on unheard");
    }
    void thePageAsItIs()
    {
        QVERIFY(opened(site()));
        web->setWantsPage(true);
        QVERIFY(web->next() == Browser::Kind::Page && onAir());
        QVERIFY(!web->isOnStage());
        QVERIFY(wait([&] { return isBlue(0.9, 0.5) && isRed(0.2, 0.22); }));
        QVERIFY(isBlue(0.01, 0.98) && isBlue(0.99, 0.98) && isBlue(0.99, 0.02));
        p->shot("browser-page");
        QVERIFY(b().engine->web.name() == "Test page" && !b().engine->web.hasLength());
        // It goes on when the operator works elsewhere.
        p->page()->setVisible(false);
        pause(600);
        QVERIFY(isOn() && isBlue(0.9, 0.5) && isRed(0.2, 0.22));
        web->setWantsPage(false);
        QVERIFY2(wait([&] { return web->isOnStage() && isRed(0.97, 0.97); }), "changed while people watch");
        web->page()->run("document.querySelector('video').remove(); 0");
        QVERIFY2(wait([&] { return web->air() == Air::Off; }, 12), "the site took it away");
    }
    void itEndsByItself()
    {
        const auto m = b().item(b().tone("music.wav", 30), Kind::Audio);
        QVERIFY(b().start(m));
        QVERIFY(opened(site("page.html", 3, false, "autoplay muted")));
        QVERIFY(onAir());
        QVERIFY2(wait([&] { return b().engine->sound()->phase() == MediaPlayback::Phase::Paused; }), "music gives way to the video");
        QVERIFY2(wait([&] { return !isOn(); }), "over");
        QVERIFY2(wait([&] { return web->air() == Air::Off && b().engine->sound()->isPlaying() && b().engine->sound()->fadeLevel() > 0.99; }), "and goes on");
    }
    void aSiteMayStartOver()
    {
        QVERIFY(opened(site()) && onAir());
        QVERIFY(wait([&] { return isRed(0.97, 0.97); }));
        web->reload();
        pause(500);
        QVERIFY(wait([&] { return web->hasVideo() && isRed(0.97, 0.97) && b().engine->web.isPlaying(); }));
        QVERIFY2(web->air() == Air::On && web->isOnStage() && isOn(), "the same page again keeps its place");
        web->open(site("other.html"));
        QVERIFY2(wait([&] { return web->air() == Air::Off && !isOn(); }), "another page does not come up by itself");
        const auto same = [](const char *x, const char *y) { return Browser::isSame(QUrl(x), QUrl(y)); };
        QVERIFY(same("https://a.org/watch?v=1&t=5", "https://a.org/watch?v=1") && !same("https://a.org/watch?v=1", "https://a.org/watch?v=2") && !same("https://a.org/", "https://b.org/"));
    }
    void otherThingsTakeOver()
    {
        QVERIFY(opened(site()));
        auto *c = b().context->commands();
        c->run(Command::videoInput(MediaEngine::browserID));
        QVERIFY2(wait([&] { return web->air() == Air::On; }), "by command");
        make::picture(b().file("a.png"), Qt::green);
        b().engine->play(b().item(b().file("a.png"), Kind::Image));
        QVERIFY2(!isOn() && b().live.media(), "media");
        QVERIFY(wait([&] { return web->air() == Air::Off; }));
        // Nobody answers there.
        int port = 0;
        { QTcpServer s; QVERIFY(s.listen(QHostAddress::LocalHost)); port = s.serverPort(); }
        web->open(QUrl(QStringLiteral("http://localhost:%1/").arg(port)));
        QVERIFY(wait([&] { return !web->problem().isEmpty(); }, 30));
        p->settle(20);
        p->shot("browser-problem");
        QVERIFY(p->says("The page did not open"));
        web->show();
        QVERIFY(web->air() == Air::Off);
        web->open(site("again.html"));
        QVERIFY(wait([&] { return web->problem().isEmpty() && web->hasVideo(); }));
        web->close();
        QVERIFY(!web->isOpen() && web->next() == Browser::Kind::Page);
        b().engine->dismiss();
        web->show();
        QVERIFY(web->air() == Air::Off && b().engine->notice());
    }
    /// While the page has the keys, the engine asks about each before the page gets it.
    void keysWhileThePageHasThem()
    {
        put(b().file("a.html"), "<title>A</title><body style='background:#0000ff'><input></body>");
        web->open(QUrl::fromLocalFile(b().file("a.html")));
        QVERIFY(wait([&] { return web->title() == "A" && !web->isLoading(); }, 30));
        int menu = 0;
        b().context->ui()->addMenu("View", "Something", KeyShortcut("Ctrl+Shift+W"), [&] { ++menu; });
        b().context->ui()->addMenu("Edit", "Everything", KeyShortcut("Ctrl+A"), [&] { menu += 100; });
        const auto track = b().item(b().tone("pad.wav", 3), Kind::Audio);
        const auto pad = b().library.addPlaylist("Pad", true);
        b().library.changePlaylist(pad, [&](MediaPlaylist &l) { l.items = {track}; DJRules r; r.shortcut = KeyShortcut("F7"); l.dj = r; });
        const auto press = [&](Qt::Key k, Qt::KeyboardModifiers m = {}, bool repeats = false) { QKeyEvent e(QEvent::KeyPress, k, m, QString(), repeats); return web->page()->onKey(e); };
        web->enter();
        p->settle(20);
        QVERIFY(press(Qt::Key_W, Qt::ControlModifier | Qt::ShiftModifier) && menu == 1);
        QVERIFY2(!press(Qt::Key_W, Qt::ControlModifier | Qt::ShiftModifier, true) && menu == 1, "held down it counts once");
        QVERIFY2(!press(Qt::Key_A, Qt::ControlModifier) && menu == 1, "choosing everything is meant for the page");
        QVERIFY(!press(Qt::Key_Left) && !press(Qt::Key_Escape));
        QVERIFY(press(Qt::Key_F7));
        QVERIFY2(wait([&] { return b().track() == std::optional(QString("pad")); }), "a pad of the DJ panel");
        QVERIFY(press(Qt::Key_L, Qt::ControlModifier));
        p->settle(20);
        auto *i = p->window.activeFocusItem();
        QVERIFY2(i && i->property("text").isValid(), "the address waits for words");
    }
    void workingWithThePage()
    {
        put(b().file("form.html"), "<title>Form</title><body style='margin:0;background:#0000ff'><button style='position:absolute;left:0;top:0;width:200px;height:100px' onclick=\"document.body.style.background='#ff0000';document.title='Pressed'\">Press</button><a href='two.html' style='position:absolute;left:0;top:150px;width:200px;height:60px;display:block'>Two</a></body>");
        put(b().file("two.html"), "<title>Two</title><body style='background:#0000ff'><script>addEventListener('click',()=>{document.title=confirm('Really?')?'Yes':'No'})</script></body>");
        web->open(QUrl::fromLocalFile(b().file("form.html")));
        QVERIFY(wait([&] { return web->title() == "Form" && !web->isLoading(); }, 30));
        const auto panel = [&] { PagePanel *r = nullptr; Pages::walk(p->window.contentItem(), [&](QQuickItem *i) { if (auto *x = qobject_cast<PagePanel *>(i)) r = x; }); return r; };
        QVERIFY(wait([&] { return panel() != nullptr; }));
        pause(300);
        QVERIFY2(!p->window.activeFocusItem() || !p->window.activeFocusItem()->property("cursorPosition").isValid() || panel()->hasActiveFocus(), "the address no longer waits for words");
        const auto press = [&](double x, double y) { const auto at = panel()->mapToScene({x, y}); p->mouse(QEvent::MouseMove, at); p->mouse(QEvent::MouseButtonPress, at); p->mouse(QEvent::MouseButtonRelease, at); };
        press(100, 50);
        QVERIFY(wait([&] { return web->title() == "Pressed"; }));
        QVERIFY2(wait([&] { const auto i = web->picture->shown(); return !i.isNull() && i.pixelColor(i.width() * 9 / 10, i.height() / 2).red() > 200; }), "the operator sees it");
        QVERIFY(!web->canGoBack());
        press(100, 180);
        QVERIFY2(wait([&] { return web->title() == "Two" && web->canGoBack(); }), qPrintable(web->title() + (web->canGoBack() ? " back" : " no way back")));
        // The page asks, and waits for the answer.
        press(100, 180);
        QVERIFY(wait([&] { return p->says("Really?"); }));
        p->fade();
        p->shot("browser-question");
        p->click("OK");
        QVERIFY(wait([&] { return web->title() == "Yes"; }));
        web->back();
        QVERIFY(wait([&] { return web->title() != "Yes" && web->canGoForward(); }));
    }
};
AMVON_TEST(BrowserTests)
#include "BrowserTests.moc"
