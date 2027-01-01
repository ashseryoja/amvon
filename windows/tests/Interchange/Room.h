#pragma once
#include "Desk.h"
#include "Interchange/Interface/Pages.h"
#include "Core/Desktop.h"
#include "Songs.h"

namespace amvon::tests {
using namespace Qt::StringLiterals;

/// The window “Import and export” on a made-up workspace, not shown on any screen. Dialogs are answered with `answer`.
struct Room {
    Scratch s;
    Place place{s(u"Workspace"_s)};
    AppContext &c{place.c};
    InterchangeModel m{&c};
    std::unique_ptr<PagesModel> pages{std::make_unique<PagesModel>(&m)};
    QStringList warnings, asked;
    QStringList reply;
    std::unique_ptr<QQmlEngine> engine;
    std::unique_ptr<QQuickWindow> w;
    std::unique_ptr<QObject> view;
    Room() { desktop::answer = [this](const desktop::Choice &c) { asked.append(c.title + u'|' + c.start); return reply; }; }
    ~Room() { pages->stop(); work::waitForAll(); view.reset(); w.reset(); engine.reset(); pages.reset(); m.settings.flush(); desktop::answer = {}; }
    void start()
    {
        engine = std::make_unique<QQmlEngine>();
        engine->addImageProvider(u"symbol"_s, new SymbolProvider);
        engine->addImageProvider(u"ground"_s, new GroundProvider);
        QObject::connect(engine.get(), &QQmlEngine::warnings, engine.get(), [this](const QList<QQmlError> &l) { for (const auto &e : l) if (!e.toString().contains(u"interchange-file")) warnings.append(e.toString()); });
    }
    QObject *show(const char *file, QSize size = {1000, 640})
    {
        static const bool ready = [] { Fonts::load(); return true; }();
        Q_UNUSED(ready)
        view.reset();
        if (!engine) {
            start();
            w = std::make_unique<QQuickWindow>();
            w->setColor(Qt::black);
            w->setGeometry(0, 0, size.width(), size.height());
            w->contentItem()->setSize(size);
        }
        QQmlComponent q(engine.get(), QUrl(u"qrc:/qt/qml/Amvon/Interchange/"_s + QLatin1String(file) + u".qml"_s));
        view.reset(q.create());
        for (const auto &e : q.errors()) warnings.append(e.toString());
        if (auto *i = qobject_cast<QQuickItem *>(view.get())) { i->setParentItem(w->contentItem()); i->setSize(size); }
        QTest::qWait(30);
        return view.get();
    }
    template<class F> static bool until(F f, int ms = 8000) { return QTest::qWaitFor(f, ms); }
    /// Waits for the task of a page and gives its report.
    Report report(const QString &page)
    {
        auto *j = pages->job(page);
        if (!until([&] { return !j->isRunning(); })) return Report(u"still running"_s);
        return j->report().value_or(Report(u"no report"_s));
    }
    /// The words to be seen in the window.
    QStringList words() const
    {
        QStringList l;
        std::function<void(QQuickItem *)> go = [&](QQuickItem *i) {
            if (!i->isVisible()) return;
            i->ensurePolished(); // Lists make their rows when a frame is drawn, and nothing is drawn here.
            if (const QString t = i->property("text").toString(); !t.isEmpty() && !l.contains(t)) l.append(t);
            for (auto *x : i->childItems()) go(x);
        };
        go(w->contentItem());
        return l;
    }
    QStringList column(RowList *l, int role) const { QStringList o; for (const auto &r : l->rows()) o.append(r.values[role].toString()); return o; }
};

} // namespace amvon::tests
