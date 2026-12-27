#include "Room.h"
#include "Screens/Outputs/OutputWindow.h"
#include "Screens/Outputs/SystemDisplays.h"
#include <QKeyEvent>
#include <QProcess>
#include <QScreen>
#include <QSettings>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <dwmapi.h>
#endif

using namespace amvon;
using namespace amvon::tests;

/// Output windows, where nobody can see them: this class starts itself once more on a platform without screens. On the Windows servers, which have a display nobody looks at, the real ones are tried as well.
class WindowTests : public QObject {
    Q_OBJECT
    static bool isInside() { return qEnvironmentVariableIsSet("AMVON_UNSEEN"); }
    static OutputPlan::Item item(const Place &p, OutputPlan::Place::Kind k)
    {
        OutputPlan::Item i; i.key = {p.screen(), 0}; i.title = QStringLiteral("Wall"); i.size = {1920, 1080}; i.place.kind = k;
        if (k == OutputPlan::Place::Kind::Display) { i.place.display = projector(); i.place.frame = projector().frame; }
        return i;
    }
#define ONLY_UNSEEN() if (!isInside()) QSKIP("runs in a program of its own")
private slots:
    void elsewhere()
    {
        if (isInside()) return;
        QProcess p;
        auto e = QProcessEnvironment::systemEnvironment();
        e.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen")); e.insert(QStringLiteral("QSG_RHI_BACKEND"), QStringLiteral("null")); e.insert(QStringLiteral("QSG_RENDER_LOOP"), QStringLiteral("basic")); e.insert(QStringLiteral("AMVON_UNSEEN"), QStringLiteral("1"));
        p.setProcessEnvironment(e);
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(QCoreApplication::applicationFilePath(), {QStringLiteral("WindowTests")});
        QVERIFY(p.waitForFinished(60000));
        QVERIFY2(p.exitCode() == 0, p.readAll().constData());
    }
    void coversExactlyItsDisplay()
    {
        ONLY_UNSEEN();
        Place p; OutputWindow w(item(p, OutputPlan::Place::Kind::Display));
        QVERIFY(w.isResting() && !w.isVisible());
        w.open(w.item(), false, {});
        QVERIFY(w.isVisible()); QCOMPARE(w.geometry(), projector().frame.toRect());
        const auto f = w.flags(); QVERIFY(f & Qt::FramelessWindowHint); QVERIFY(f & Qt::WindowStaysOnTopHint); QCOMPARE(f & Qt::WindowType_Mask, Qt::Tool); QCOMPARE(w.cursor().shape(), Qt::BlankCursor);
        QCOMPARE(w.output()->size(), QSizeF(1920, 1080));
        auto half = w.item(); half.target.frame = {0.5, 0, 0.5, 1}; half.place.frame = area(half.target, projector().frame); w.update(half);
        QCOMPARE(w.geometry(), QRect(1512 + 960, 0, 960, 1080)); QCOMPARE(w.output()->size(), QSizeF(960, 1080));
        w.rest(); QVERIFY(w.isResting() && !w.isVisible());
        w.open(half, false, {}); QVERIFY(w.isVisible() && !w.isResting());
    }
    void restsBetweenShows()
    {
        ONLY_UNSEEN();
        Place p; SystemPresenter s; const auto i = item(p, OutputPlan::Place::Kind::Display);
        const auto count = [] { int n = 0; for (auto *w : QGuiApplication::topLevelWindows()) n += dynamic_cast<OutputWindow *>(w) != nullptr; return n; };
        for (int n = 0; n < 3; ++n) { auto o = s.present(i, false, {}); o->show(TestPattern::Red); QCOMPARE(count(), 1); o.reset(); QCOMPARE(count(), 1); }
        auto a = s.present(i, false, {}); auto other = i; other.key.output = 1; auto b = s.present(other, false, {}); QCOMPARE(count(), 2);
    }
    void keysMayTakeTheWindowAway()
    {
        ONLY_UNSEEN();
        Place p; SystemPresenter s; std::unique_ptr<ShownOutput> o; int heard = 0;
        OutputEvents e; e.key = [&](const QKeyEvent &k) { ++heard; if (k.key() == Qt::Key_Escape) o.reset(); return true; };
        o = s.present(item(p, OutputPlan::Place::Kind::Display), true, e);
        OutputWindow *w = nullptr; for (auto *x : QGuiApplication::topLevelWindows()) if (auto *y = dynamic_cast<OutputWindow *>(x)) w = y;
        QVERIFY(w); QTest::keyClick(w, Qt::Key_Right); QCOMPARE(heard, 1); QTest::keyClick(w, Qt::Key_Escape); QCOMPARE(heard, 2); QVERIFY(!o && w->isResting());
    }
    void aPlainWindowRemembersItsPlace()
    {
        ONLY_UNSEEN();
        Place p; int closed = 0; OutputEvents e; e.closed = [&] { ++closed; };
        OutputWindow w(item(p, OutputPlan::Place::Kind::Window)); w.open(w.item(), false, e);
        QCOMPARE(w.size(), QSize(960, 540)); QCOMPARE(w.flags() & Qt::WindowType_Mask, Qt::Window); QCOMPARE(w.title(), QStringLiteral("Wall"));
        w.setGeometry(40, 50, 640, 360); w.close(); QCOMPARE(closed, 1); QVERIFY(w.isResting());
        w.open(w.item(), false, e); QCOMPARE(w.geometry(), QRect(40, 50, 640, 360));
        w.rest(); QSettings().setValue(QStringLiteral("OutputWindows/%1 0").arg(text(p.screen())), QRect(90000, 0, 640, 360)); // the display it was on is gone
        w.open(w.item(), false, e); QVERIFY(w.x() < 5000);
    }
#ifdef Q_OS_WIN
    void theRealOneOnWindows()
    {
        if (isInside() || !qEnvironmentVariableIsSet("GITHUB_ACTIONS")) QSKIP("only on the servers, where nobody looks at the display");
        Place p; SystemDisplays all;
        const auto l = all.displays(); QVERIFY(!l.isEmpty()); QVERIFY(l[0].isMain && l[0].id != 0 && !l[0].name.isEmpty()); QVERIFY(l[0].pixels.width() >= 640);
        const auto m = *native::monitor(l[0].id);
        qInfo() << l[0].name << l[0].summary() << l[0].uuid.value_or(QString()) << m.pixels << m.screen->devicePixelRatio();
        auto i = item(p, OutputPlan::Place::Kind::Display); i.place.display = l[0]; i.place.frame = l[0].frame;
        OutputWindow w(i); w.open(i, false, {});
        const auto h = reinterpret_cast<HWND>(w.winId());
        const auto rect = [&] { RECT r; GetWindowRect(h, &r); return QRect(r.left, r.top, r.right - r.left, r.bottom - r.top); };
        QCOMPARE(rect(), m.pixels);
        const auto style = GetWindowLongPtrW(h, GWL_EXSTYLE); QVERIFY(style & WS_EX_TOPMOST); QVERIFY(style & WS_EX_TOOLWINDOW); QVERIFY(!(GetWindowLongPtrW(h, GWL_STYLE) & (WS_CAPTION | WS_THICKFRAME)));
        QVERIFY(GetForegroundWindow() != h);
        const auto isCloaked = [&] { DWORD v = 0; DwmGetWindowAttribute(h, 14, &v, sizeof v); return v != 0; };
        QTRY_VERIFY_WITH_TIMEOUT(!isCloaked(), 3000); // the first picture is there
        SetWindowPos(h, nullptr, 50, 50, 300, 200, SWP_NOZORDER | SWP_NOACTIVATE); QCOMPARE(rect(), m.pixels); // nobody moves it
        w.setGeometry(0, 0, 200, 100); QCOMPARE(rect(), m.pixels);
        w.rest(); QVERIFY(!IsWindowVisible(h));
        QElapsedTimer t; t.start(); w.open(i, false, {}); const auto took = t.elapsed(); QTRY_VERIFY_WITH_TIMEOUT(!isCloaked(), 3000);
        qInfo() << "SPEED turned on again after" << t.elapsed() << "ms, of them on the main thread" << took;
    }
#endif
};
AMVON_TEST(WindowTests)
#include "WindowTests.moc"
