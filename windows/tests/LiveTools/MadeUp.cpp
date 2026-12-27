#include "Desk.h"
#include <QDirIterator>

using namespace amvon;

/// Not a test: puts made-up timers, props and macros into a workspace, to look at the pages. `AMVON_MADE_UP=<folder> LiveToolsTests MadeUp fill`,
/// and with such a workspace pictures of pages the program does not open by itself: `AMVON_MADE_UP=… AMVON_PICTURES=<folder> LiveToolsTests MadeUp look`
class MadeUp : public QObject {
    Q_OBJECT
private slots:
    void fill()
    {
        const QString folder = qEnvironmentVariable("AMVON_MADE_UP");
        if (folder.isEmpty()) QSKIP("only on request");
        Workspace ws(folder);
        TimerSpec service, talk, up;
        service.name = QStringLiteral("Service begins"); service.kind = TimerSpec::Kind::until(10 * 3600);
        talk.name = QStringLiteral("Talk"); talk.kind = TimerSpec::Kind::countdown(35 * 60); talk.allowsOverrun = true;
        up.name = QStringLiteral("Break"); up.kind = TimerSpec::Kind::elapsed(0);
        ws.timers.edit([&](auto &l) { l = {service, talk, up}; });
        const auto size = propArt::canvas(ws);
        auto prop = [&](const char *name, const ProSlide &s, const char *collection) { PropSpec p; p.name = QString::fromLatin1(name); p.collection = QString::fromLatin1(collection); p.slide = s.raw.encoded(); ws.props.edit([&](auto &l) { l.append(p); }); return p.id; };
        auto third = propArt::text(QStringLiteral("Anna Example"), size);
        { auto l = third.elements(); l[0].setFrame({120, 820, 760, 130}); l[0].setFillEnabled(true); l[0].setFillColor(ProColor(0.1, 0.35, 0.9, 1)); third.setElements(l); }
        const auto name = prop("Speaker", third, "Default");
        prop("Badge", propArt::shape(propArt::allShapes[1], size), "Default");
        auto clock = propArt::text(QStringLiteral("10:00"), size);
        { auto l = clock.elements(); propArt::setLink(l[0], {propArt::Link::Kind::Clock, {}}, {}); l[0].setFrame({1500, 60, 360, 140}); clock.setElements(l); }
        prop("Clock", clock, "Corners");
        QString song;
        QDirIterator it(folder + QStringLiteral("/Libraries"), {QStringLiteral("*.pro")}, QDir::Files, QDirIterator::Subdirectories);
        if (it.hasNext()) song = it.next();
        auto macro = [&](const char *name, const char *symbol, ProColor c, const char *collection, const QList<Command> &steps) { MacroSpec m; m.name = QString::fromLatin1(name); m.symbol = QString::fromLatin1(symbol); m.color = c; m.collection = QString::fromLatin1(collection); m.commands = steps; ws.macros.edit([&](auto &l) { l.append(m); }); return m.id; };
        AppContext context(&ws);
        auto &d = *context.documents()->document(song);
        const auto quiet = macro("Quiet", "moon", ProColor(0.55, 0.62, 0.95), "Default", {Command::clear(OutputLayer::Audio)});
        macro("Begin the service", "sunrise", ProColor(0.95, 0.75, 0.35), "Default",
              {Command::look(ws.looks.items().first().id), Command::timer(service.id, Command::TimerCommand::Start), Command::showTimer(service.id, true), Command::slide(song, d.sequence().first().cue.id()), Command::prop(name, true), Command::adjustTimer(talk.id, 60), Command::macro(quiet, QStringLiteral("Quiet")), Command::midi({0x90, 60, 100}), Command::prop(QUuid::createUuid(), true)});
        macro("Speaker", "person.wave.2", ProColor(0.45, 0.8, 0.55), "Default", {Command::prop(name, true), Command::timer(talk.id, Command::TimerCommand::Start)});
        macro("Lights down", "lightbulb.slash", ProColor(0.9, 0.5, 0.5), "Lights", {Command::midi({0xB0, 7, 0})});
        macro("Lights up", "lightbulb", ProColor(0.95, 0.85, 0.4), "Lights", {Command::midi({0xB0, 7, 127})});
        ws.flush();
    }
    void look()
    {
        const QString folder = qEnvironmentVariable("AMVON_PICTURES");
        if (folder.isEmpty()) QSKIP("only on request");
        const QString root = qEnvironmentVariable("AMVON_MADE_UP");
        auto show = [&](const char *name, const QString &file, const QSize &size, const std::function<void(Desk &)> &prepare = {}) {
            qInfo("%s", name);
            Desk d(file, size, {}, root);
            if (prepare) prepare(d);
            d.draw();
            QTest::qWait(300);
            d.draw();
            d.draw().save(folder + QStringLiteral("/%1.png").arg(QString::fromLatin1(name)));
            for (const auto &w : std::as_const(d.warnings)) qWarning("%s", qPrintable(w));
        };
        const QString window = QStringLiteral("ToolsWindow"), timers = QStringLiteral("TimersPanel"), macros = QStringLiteral("MacrosPanel");
        const QSize big(984, 632), narrow(328, 760);
        const auto section = [](const char *s) { return [s](Desk &d) { d.b.tools->setSectionName(QString::fromLatin1(s)); d.settle(); }; };
        show("props", window, big, section("props"));
        show("macros", window, big, section("macros"));
        show("macros-steps", window, {984, 1300}, [&](Desk &d) { d.b.tools->setSectionName(QStringLiteral("macros")); d.b.tools->select(d.b.ws().macros.items()[1].id); });
        show("timers-own", window, big, [&](Desk &d) { const auto t = d.b.ws().timers.items()[1].id; d.b.tools->settings->setStyle(TimerStyle(), t); d.b.tools->select(text(t)); });
        show("look", timers, narrow, [](Desk &d) { d.b.tools->editLook(); });
        show("new-timer", timers, narrow, [](Desk &d) { d.click(QStringLiteral("Add timer")); d.fade(); });
        show("macros-tiles", macros, narrow, [](Desk &d) { d.b.tools->setMacrosAsList(false); });
        show("macros-list", macros, narrow, [](Desk &d) { d.b.tools->setMacrosAsList(true); });
        show("timer-menu", timers, narrow, [](Desk &d) { d.click({150, 160}, Qt::RightButton); d.fade(); });
        show("prop-menu", QStringLiteral("PropsPanel"), narrow, [](Desk &d) { d.click(QStringLiteral("Add prop")); d.fade(); });
        show("prop-text", window, big, [](Desk &d) { d.b.tools->setSectionName(QStringLiteral("props")); d.b.tools->select(text(d.b.ws().props.items()[2].id)); });
    }
};
AMVON_TEST(MadeUp)
#include "MadeUp.moc"
