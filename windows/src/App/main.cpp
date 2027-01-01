#include "Design/Fonts.h"
#include "Leaving.h"
#include "Shortcuts.h"
#include "System.h"
#include "Tray.h"
#include "AppWindows.h"
#include "modules.h"
#include <functional>
#include <algorithm>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QLocalServer>
#include <QLoggingCategory>
#include <QLocalSocket>
#include <QLockFile>
#include <QQuickItem>
#include <QSettings>
#include <QStandardPaths>
#include <QStyleHints>
#include <QTimer>
#include <cstdio>

// Options for development and tests:
//   AMVON_WORKSPACE=<folder>   use another workspace instead of the user's; the app's own settings go there too
//   AMVON_SILENT=1             modules make no sound and open no device
//   --mode <id>                start in this mode;  --window <id>  also open this window ("settings" for settings, "tray" for the one over the icon beside the clock)
//   --open <text>              open the first presentation whose name contains the text;  --slide <n>  also present its slide n
//   --play <names>             start these playlists of the DJ panel, tracks, pictures or videos, with commas between them
//   --tool <id>, --page <id>   choose a tool in the right column, or a page in settings;  --wait <seconds>  before the snapshot
//   --size <w>x<h>             size of the main window, or `max`
//   --menus                    print the menus with the shortcuts of Windows and any used twice, then quit
//   --do <menu item>           run a menu item by its title once everything is open
//   --snapshot <file.png>      draw the front window to a picture and quit; nothing appears on the screen or on outputs
using namespace amvon;

static QStringList arguments;
static QString option(const char *n) { const auto i = arguments.indexOf(QLatin1String(n)); return i >= 0 && i + 1 < arguments.size() ? arguments[i + 1] : QString(); }
static bool has(const char *n) { return arguments.contains(QLatin1String(n)); }

static void openFile(AppContext &context, const QString &path, bool turnsTo = true)
{
    QString error;
    auto *d = context.documents()->document(path, &error);
    if (!d) { context.ui()->notices()->post(QStringLiteral("“%1” could not be opened. %2").arg(QFileInfo(path).fileName(), error)); return; }
    context.documents()->setCurrent(d);
    if (turnsTo) context.ui()->setMode(QStringLiteral("show"));
}
static void printMenus(const UIRegistry &ui)
{
    QHash<QString, QString> used;
    int twice = 0;
    for (const auto &m : ui.menus()) {
        std::printf("%s\n", qPrintable(m.toMap()["menu"].toString()));
        for (const auto &i : m.toMap()["items"].toList()) {
            const auto o = i.toMap();
            const QString key = o["windowsKey"].toString(), title = o["title"].toString();
            std::printf("  %-40s %s\n", qPrintable(title), qPrintable(key));
            if (!key.isEmpty()) { if (used.contains(key)) { std::printf("  !! %s is used by “%s” too\n", qPrintable(key), qPrintable(used[key])); ++twice; } used.insert(key, title); }
        }
    }
    std::printf("%d shortcuts used twice\n", twice);
}

int main(int argc, char **argv)
{
    for (int i = 0; i < argc; ++i) arguments.append(QString::fromLocal8Bit(argv[i]));
    if (has("--help")) { std::printf("Amvon %s\nThe options are listed at the top of src/App/main.cpp.\n", AMVON_VERSION); return 0; }
    const bool quiet = has("--snapshot") || has("--menus");
#ifdef Q_OS_MACOS
    if (quiet) qputenv("QT_MAC_DISABLE_FOREGROUND_APPLICATION_TRANSFORM", "1");
#endif
    if (!quiet) platform::prepare();
    // The players describe every file they open. The log is for problems.
    QLoggingCategory::setFilterRules(QStringLiteral("qt.multimedia.*.info=false\nqt.multimedia.*.debug=false"));
    QCoreApplication::setOrganizationName(QStringLiteral("Amvon"));
    QCoreApplication::setApplicationName(QStringLiteral("Amvon"));
    QCoreApplication::setApplicationVersion(QStringLiteral(AMVON_VERSION));
    QGuiApplication app(argc, argv);
    arguments = QCoreApplication::arguments();
    QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Dark);
    QGuiApplication::setWindowIcon(QIcon(QStringLiteral(":/amvon/icon.png")));
    QGuiApplication::setQuitOnLastWindowClosed(false); // the main window decides

    const QString root = files::standard(qEnvironmentVariable("AMVON_WORKSPACE", Workspace::defaultRoot()));
    QDir().mkpath(root + QStringLiteral("/Settings"));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, root + QStringLiteral("/Settings"));

    // Two copies would write the same files. A second start hands its files to the first and ends.
    const QString address = QStringLiteral("amvon-") + QString::number(qHash(root.toLower()), 16);
    QLockFile lock(root + QStringLiteral("/Settings/in-use.lock"));
    lock.setStaleLockTime(0);
    if (!quiet && !lock.tryLock(100)) {
        QLocalSocket s;
        s.connectToServer(address);
        if (s.waitForConnected(1500)) {
            QStringList paths;
            for (const auto &a : arguments.mid(1)) if (a.endsWith(QStringLiteral(".pro"), Qt::CaseInsensitive)) paths.append(files::standard(a));
            platform::allowOthersToFront();
            s.write(paths.join(u'\n').toUtf8() + '\n');
            s.waitForBytesWritten(1500);
            return 0;
        }
    }

    if (!quiet) platform::keepProblems(root + QStringLiteral("/Settings/Amvon/Problems"));
    Fonts::load();
#ifdef Q_OS_WIN
    QQuickWindow::setTextRenderType(QQuickWindow::NativeTextRendering);
#endif
    Workspace workspace(root);
    AppContext context(&workspace);
    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("symbol"), new SymbolProvider);
    engine.addImageProvider(QStringLiteral("ground"), new GroundProvider);
    engine.setInitialProperties({});
    context.setProperty("engine", QVariant::fromValue<QObject *>(&engine)); // modules add picture providers through it
    if (const QString p = option("--page"); !p.isEmpty()) context.ui()->setSettingsPage(p);

    Windows windows(&context, &engine, !quiet);
    auto *ui = context.ui();
    auto modules = makeModules();
    for (auto &m : modules) m->activate(&context);
    int n = 1;
    for (const auto &e : ui->entries(QStringLiteral("mode"))) {
        const QString id = e.toMap()["id"].toString(), title = e.toMap()["title"].toString();
        if (n <= 9) ui->addMenu(QStringLiteral("View"), title, KeyShortcut::parse(QStringLiteral("Ctrl+%1").arg(n++)), [ui, id] { ui->setMode(id); ui->openWindow(QStringLiteral("main")); });
    }
    Leaving *leaving = nullptr;
    ui->addMenu(QStringLiteral("File"), QStringLiteral("Settings…"), "Ctrl+,", [ui] { ui->openWindow(QStringLiteral("settings")); });
    ui->addMenu(QStringLiteral("File"), QStringLiteral("Quit"), "Ctrl+Q", [&leaving] { if (leaving) leaving->leave(); });
    ui->addMenu(QStringLiteral("Window"), QStringLiteral("Close window"), "Ctrl+W", [] { if (auto *w = QGuiApplication::focusWindow()) w->close(); });
    Shortcuts shortcuts(&context);
    QObject::connect(&shortcuts, &Shortcuts::menuWanted, &app, [&windows] { if (auto *w = windows.window(QStringLiteral("main"))) { w->requestActivate(); QMetaObject::invokeMethod(w, "openMenu"); } });
    app.installEventFilter(&shortcuts);

    if (const QString m = option("--mode"); !m.isEmpty()) ui->setMode(m);
    if (const QString t = option("--tool"); !t.isEmpty()) ui->setTool(t);
    auto *main = windows.open(QStringLiteral("main"));
    if (!main) return 1;
    const auto sized = [](QWindow *w) { if (const auto s = option("--size").split(u'x'); s.size() == 2) w->resize(std::max(s[0].toInt(), w->minimumWidth()), std::max(s[1].toInt(), w->minimumHeight())); };
    sized(main);
    if (option("--size") == QStringLiteral("max") && !quiet) main->showMaximized();
    if (quiet) Windows::settle(main);
    QObject::connect(main, &QWindow::visibleChanged, &app, [&](bool visible) { if (!visible && !quiet) app.quit(); });
    std::unique_ptr<Tray> tray;
    if (!quiet) tray = std::make_unique<Tray>(&context, &windows);
    leaving = new Leaving(&context, main);
    if (const QString id = option("--window"); id == u"tray" && tray) QTimer::singleShot(1000, tray.get(), &Tray::toggle); else if (!id.isEmpty()) windows.open(id);
    if (const QString p = option("--page"); !p.isEmpty()) if (auto *w = windows.window(QStringLiteral("settings"))) w->setProperty("selected", p); // QML does not see the property set above

    for (const auto &a : arguments.mid(1)) if (a.endsWith(QStringLiteral(".pro"), Qt::CaseInsensitive) && QFileInfo::exists(a)) openFile(context, a);
    if (const QString text = option("--open"); !text.isEmpty())
        for (const auto &l : workspace.libraries()) for (const auto &p : workspace.presentations(l))
            if (!context.documents()->current() && QFileInfo(p).completeBaseName().contains(text, Qt::CaseInsensitive)) {
                openFile(context, p, option("--mode").isEmpty());
                if (const int slide = option("--slide").toInt(); slide > 0) if (auto *d = context.documents()->current(); d && slide <= d->sequence().size()) context.commands()->show(d->sequence()[slide - 1].cue.id(), d, slide - 1);
            }

    for (const auto &wanted : option("--play").split(u',', Qt::SkipEmptyParts)) {
        const auto name = wanted.trimmed();
        std::optional<Command> play;
        for (const auto &l : workspace.media.items()) {
            if (l.name == name && l.dj) play = Command::playlist(l.id, Command::PlaylistCommand::Play);
            for (const auto &i : l.items) if (!play && i.name == name) { if (i.kind == MediaItem::Kind::Audio) context.live()->setAudio(LiveMedia{i}); else context.live()->setMedia(LiveMedia{i}); }
        }
        if (play) context.commands()->run(*play);
    }

    QLocalServer server;
    if (!quiet) {
        QLocalServer::removeServer(address);
        server.listen(address);
        QObject::connect(&server, &QLocalServer::newConnection, &app, [&] {
            auto *s = server.nextPendingConnection();
            QObject::connect(s, &QLocalSocket::disconnected, s, &QObject::deleteLater);
            QObject::connect(s, &QLocalSocket::readyRead, s, [&, s] { for (const auto &p : QString::fromUtf8(s->readAll()).split(u'\n', Qt::SkipEmptyParts)) openFile(context, p); windows.open(QStringLiteral("main")); });
        });
    }
    if (const QString title = option("--do"); !title.isEmpty()) QTimer::singleShot(1500, &app, [ui, title] { for (const auto &i : ui->menuItems()) if (i.title == title && i.action) { const auto run = i.action; run(); return; } });
    if (has("--menus")) QTimer::singleShot(500, &app, [&] { printMenus(*ui); app.quit(); });
    if (const QString path = option("--snapshot"); !path.isEmpty())
        QTimer::singleShot(int(1000 * (option("--wait").isEmpty() ? 2.0 : option("--wait").toDouble())), &app, [&, path, sized] {
            const QString id = option("--window");
            auto *w = windows.window(id.isEmpty() ? QStringLiteral("main") : id);
            if (!w) return app.exit(1);
            sized(w);
            // A window nobody sees is laid out only when it is drawn: do it before, so that thumbnails learn their size and are ready.
            const std::function<void(QQuickItem *)> lay = [&](QQuickItem *i) { for (auto *c : i->childItems()) lay(c); i->ensurePolished(); };
            for (int n = 0; n < 3; ++n) { Windows::settle(w); lay(w->contentItem()); }
            QTimer::singleShot(400, w, [&app, w, path] { app.exit(w->grabWindow().save(path) ? 0 : 1); });
        });

    // Once: when the computer shuts down, this signal is the last thing the program hears.
    const auto finish = [&, isDone = false]() mutable {
        if (std::exchange(isDone, true)) return;
        tray.reset();
        context.saveAll();
        for (auto &m : modules) m->finish();
        workspace.flush();
    };
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &app, finish);
    return app.exec();
}
