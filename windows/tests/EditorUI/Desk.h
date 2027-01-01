#pragma once
#include "Core/Feature.h"
#include "EditorUI/Canvas.h"
#include "EditorUI/Commands.h"
#include "Tests.h"
#include <QKeyEvent>
#include <QMimeData>

using namespace amvon;
using namespace amvon::editor;

inline ProElement box(const QString &name, const QString &text, const ProRect &f, double size = 60)
{
    TextStyle s;
    s.character.font = QStringLiteral("ArialMT"); s.character.size = size;
    s.paragraph.alignment = ProElement::Alignment::Center;
    ProElement e(name, f, RichText(text, s).rtf());
    e.raw.setInt(4, 2);
    e.raw.setString(66, QStringLiteral("future element"));
    return e;
}
inline ProElement solidShape(const ProRect &f) { return makeShape(QStringLiteral("Shape"), f); }

/// A throw-away workspace with one invented presentation.
struct Desk {
    QTemporaryDir dir;
    Workspace ws{dir.path()};
    AppContext context{&ws};
    PresentationDocument *doc;
    /// The clipboard of these tests.
    std::unique_ptr<QMimeData> board;
    QList<QObject *> made;
    explicit Desk(int slides = 2)
    {
        doc = context.documents()->create(QStringLiteral("Sample"), ws.libraries().first());
        static const QStringList words{QStringLiteral("Morning light\nover the hills"), QStringLiteral("Rivers run slowly\nto the open sea"), QStringLiteral("Stars above us\nshine all night")};
        doc->edit("Fill", [&](ProPresentation &p) {
            p.cues.clear();
            ProGroup a(QStringLiteral("Verse 1"), ProColor(0.13, 0.55, 0.60)), b(QStringLiteral("Chorus"), ProColor(0.82, 0.42, 0.20));
            for (int i = 0; i < slides; ++i) {
                auto c = ProCue::blank({1920, 1080});
                auto s = *c.slide();
                s.setDrawsBackground(true); s.setBackground(ProColor(0.05, 0.10, 0.16));
                s.setElements({box(QStringLiteral("Main"), words[i % 3], {160, 340, 1600, 300}, 96), box(QStringLiteral("Translation"), QStringLiteral("second line %1").arg(i + 1), {160, 700, 1600, 120}, 48)});
                s.raw.setString(77, QStringLiteral("future slide"));
                c.setSlide(s);
                c.raw.setString(88, QStringLiteral("future cue"));
                p.cues.append(c);
                auto &g = i < 2 ? a : b;
                g.setCueIDs(g.cueIDs() + QStringList{c.id()});
            }
            p.groups = slides > 2 ? QList{a, b} : QList{a};
        });
        context.documents()->setCurrent(doc);
        start = steps();
    }
    ~Desk()
    {
        qDeleteAll(made);
        // What the editor made of the file, for `scripts/check-format`: AMVON_WRITTEN=<folder>.
        if (const auto to = qEnvironmentVariable("AMVON_WRITTEN"); !to.isEmpty()) { static int n = 0; files::write(QStringLiteral("%1/%2.pro").arg(to).arg(++n), doc->content().encoded()); }
    }
    SlideEditor *editor(int slide = 0) { return keep(new SlideEditor(&context, new DocumentHost(doc), doc->content().cues[slide].id())); }
    SlideEditor *keep(SlideEditor *e)
    {
        e->board.read = [this]() -> const QMimeData * { return board.get(); };
        e->board.write = [this](QMimeData *m) { board.reset(m); };
        made.append(e);
        return e;
    }
    CanvasItem *canvas(SlideEditor *e, const QSizeF &size = {1000, 640})
    {
        auto *o = new CanvasOptions(nullptr, false);
        auto *c = new CanvasItem(nullptr, o);
        o->setParent(c);
        c->isDirect = true;
        c->setSize(size);
        c->setEditor(e);
        made.prepend(c);
        return c;
    }
    ProSlide slide(int i = 0) const { return *doc->content().cues[i].slide(); }
    /// Steps that can be taken back since the start.
    int steps() const { const QSignalBlocker quiet(doc); int n = 0; auto *d = doc; while (d->canUndo()) { d->undo(); ++n; } for (int i = 0; i < n; ++i) d->redo(); return n; }
    int changes() const { return steps() - start; }
    int start = 0;
};
/// One drag in slide coordinates, with a stop on the way like a real one.
inline void pull(CanvasItem *c, const QPointF &a, const QPointF &b, Qt::KeyboardModifiers m = Qt::ControlModifier)
{
    c->down(c->toView(a)); c->moved(c->toView((a + b) / 2), m); c->moved(c->toView(b), m); c->up(c->toView(b));
}
inline void click(CanvasItem *c, const QPointF &a, int clicks = 1, Qt::KeyboardModifiers m = {}) { c->down(c->toView(a), clicks, m); c->up(c->toView(a)); }
inline bool key(QQuickItem *c, int k, Qt::KeyboardModifiers m = {}, const QString &text = {})
{
    QKeyEvent e(QEvent::KeyPress, k, m, text);
    QCoreApplication::sendEvent(c, &e);
    return e.isAccepted();
}
inline void type(QQuickItem *c, const QString &words) { for (const QChar &x : words) key(c, x == u'\n' ? int(Qt::Key_Return) : int(x.toUpper().unicode()), {}, x == u'\n' ? QStringLiteral("\r") : QString(x)); }

#define NEAR(a, b, by) QVERIFY2(qAbs(double(a) - double(b)) <= (by), qPrintable(QStringLiteral("%1 is not near %2").arg(double(a)).arg(double(b))))
