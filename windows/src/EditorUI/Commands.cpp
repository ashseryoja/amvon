#include "Commands.h"
#include "Surface.h"
#include <QGuiApplication>
#include <QQuickWindow>
#include <algorithm>

namespace amvon::editor {

namespace commands {
using E = SlideEditor;
static bool always(const E *) { return true; }
/// While typing, these belong to the words.
static bool objects(const E *e) { return e->selectedCount() > 0 && !e->isTyping(); }
static int loose(const E *e) { const auto l = e->selected(); return int(std::count_if(l.cbegin(), l.cend(), [](const ProElement &x) { return !x.isLocked(); })); }
/// Locked objects take no changes.
static bool changeable(const E *e) { return loose(e) > 0; }
static bool several(const E *e) { return loose(e) > 2; }
static bool words(const E *e)
{
    if (e->isTyping()) return true;
    const auto l = e->selected();
    return std::any_of(l.cbegin(), l.cend(), [](const ProElement &x) { return !x.isLocked() && (isTextBox(x) || x.rtf()); });
}

const QList<EditorCommand> &insert()
{
    static const QList<EditorCommand> l{
        {QStringLiteral("Add text"), "Ctrl+Shift+T", [](E *e) { e->insertText(); }, always},
        {QStringLiteral("Add rectangle"), {}, [](E *e) { e->insertShape(ProShape(), QStringLiteral("Rectangle")); }, always},
        {QStringLiteral("Add image or video…"), "Ctrl+Shift+M", [](E *e) { emit e->picturesWanted(); }, always},
    };
    return l;
}
const QList<EditorCommand> &arrange()
{
    using O = E::Order;
    using S = E::Side;
    static const QList<EditorCommand> l{
        {QStringLiteral("Duplicate"), "Ctrl+D", [](E *e) { e->duplicate(); }, objects},
        {QStringLiteral("Delete"), {}, [](E *e) { e->remove(); }, [](const E *e) { return !e->isTyping() && changeable(e); }},
        {QStringLiteral("Bring to front"), "Ctrl+Shift+]", [](E *e) { e->arrange(O::Front); }},
        {QStringLiteral("Bring forward"), "Ctrl+]", [](E *e) { e->arrange(O::Forward); }},
        {QStringLiteral("Send backward"), "Ctrl+[", [](E *e) { e->arrange(O::Backward); }},
        {QStringLiteral("Send to back"), "Ctrl+Shift+[", [](E *e) { e->arrange(O::Back); }},
        {QStringLiteral("Lock or unlock"), "Ctrl+L", [](E *e) {
            bool on = false;
            for (const auto &o : e->selected()) on |= !o.isLocked();
            e->applySelected(on ? QStringLiteral("Lock") : QStringLiteral("Unlock"), [on](ProElement &o) { o.setLocked(on); }, true);
        }},
        {QStringLiteral("Hide or show"), "Ctrl+Shift+H", [](E *e) {
            bool on = false;
            for (const auto &o : e->selected()) on |= !o.isHidden();
            e->applySelected(on ? QStringLiteral("Hide") : QStringLiteral("Show"), [on](ProElement &o) { o.setHidden(on); }, true);
        }},
        {QStringLiteral("Fill slide"), {}, [](E *e) { e->fillSlide(); }, changeable},
        {QStringLiteral("Align left"), {}, [](E *e) { e->align(S::Left); }, changeable},
        {QStringLiteral("Align centre"), {}, [](E *e) { e->align(S::CenterX); }, changeable},
        {QStringLiteral("Align right"), {}, [](E *e) { e->align(S::Right); }, changeable},
        {QStringLiteral("Align top"), {}, [](E *e) { e->align(S::Top); }, changeable},
        {QStringLiteral("Align middle"), {}, [](E *e) { e->align(S::CenterY); }, changeable},
        {QStringLiteral("Align bottom"), {}, [](E *e) { e->align(S::Bottom); }, changeable},
        {QStringLiteral("Distribute horizontally"), {}, [](E *e) { e->distribute(true); }, several},
        {QStringLiteral("Distribute vertically"), {}, [](E *e) { e->distribute(false); }, several},
    };
    return l;
}
const QList<EditorCommand> &style()
{
    static const QList<EditorCommand> l{
        {QStringLiteral("Copy style"), "Ctrl+Shift+C", [](E *e) { e->copyStyle(); }},
        {QStringLiteral("Paste style"), "Ctrl+Shift+V", [](E *e) { e->pasteStyle(); }, [](const E *e) { return E::copiedStyle && changeable(e); }},
    };
    return l;
}
const QList<EditorCommand> &text()
{
    static const QList<EditorCommand> l{
        {QStringLiteral("Bold"), "Ctrl+B", [](E *e) { e->toggleBold(); }, words},
        {QStringLiteral("Italic"), "Ctrl+I", [](E *e) { e->toggleItalic(); }, words},
        {QStringLiteral("Underline"), "Ctrl+U", [](E *e) { e->toggleUnderline(); }, words},
        {QStringLiteral("Bigger text"), "Ctrl+Shift+.", [](E *e) { e->resizeText(1.1); }, words},
        {QStringLiteral("Smaller text"), "Ctrl+Shift+,", [](E *e) { e->resizeText(1 / 1.1); }, words},
    };
    return l;
}
const QList<EditorCommand> &view()
{
    static const QList<EditorCommand> l{
        {QStringLiteral("Zoom in"), "Ctrl+=", [](E *e) { e->zoomBy(1.25); }, always},
        {QStringLiteral("Zoom out"), "Ctrl+-", [](E *e) { e->zoomBy(0.8); }, always},
        {QStringLiteral("Fit slide"), "Ctrl+0", [](E *e) { e->requestZoom(0); }, always},
    };
    return l;
}
const QList<EditorCommand> &all() { static const QList<EditorCommand> l = insert() + arrange() + style() + text() + view(); return l; }
const EditorCommand *find(const QString &title)
{
    for (const auto &c : all()) if (c.title == title) return &c;
    return nullptr;
}
static bool perform(const EditorCommand &c, E *e)
{
    if (!e || !e->hasSlide() || !c.enabled(e)) return false;
    c.run(e);
    e->commit();
    return true;
}
bool run(const QString &title, E *e) { const auto *c = find(title); return c && perform(*c, e); }
bool run(const KeyShortcut &key, E *e)
{
    // The key with the plus on it, with or without Shift.
    static const KeyShortcut plus("Ctrl+Shift+=");
    if (key.matches(plus)) return run(QStringLiteral("Zoom in"), e);
    for (const auto &c : all()) if (c.key.isValid() && c.key.matches(key)) return perform(c, e);
    return false;
}

static QVariantMap plain(const QString &id, const QString &title, const char *key = nullptr, bool enabled = true)
{
    return {{QStringLiteral("id"), id}, {QStringLiteral("title"), title}, {QStringLiteral("key"), key ? KeyShortcut(key).title() : QString()}, {QStringLiteral("enabled"), enabled}};
}
QVariantMap entry(const EditorCommand &c, const E *e) { return {{QStringLiteral("id"), c.title}, {QStringLiteral("title"), c.title}, {QStringLiteral("key"), c.key.isValid() ? c.key.title() : QString()}, {QStringLiteral("enabled"), c.enabled(e)}}; }
QVariantList contextMenu(const E *e, const QList<ProElement> &under)
{
    QVariantList m;
    const QVariantMap line{{QStringLiteral("line"), true}};
    const auto add = [&](const QList<EditorCommand> &l, qsizetype from, qsizetype to) { for (auto i = from; i < to; ++i) m.append(entry(l[i], e)); };
    if (!e->selectedCount()) {
        add(insert(), 0, insert().size());
        m.append(line);
        m.append(plain(QStringLiteral("paste"), QStringLiteral("Paste"), "Ctrl+V", e->canPaste()));
        m.append(plain(QStringLiteral("all"), QStringLiteral("Select all"), "Ctrl+A", !e->elements().isEmpty()));
    } else {
        if (const auto l = e->selected(); l.size() == 1) {
            const auto &o = l.first();
            m.append(plain(QStringLiteral("type"), isTextBox(o) ? QStringLiteral("Edit text") : QStringLiteral("Add text to shape"), nullptr, !o.isLocked()));
            if (!isTextBox(o) && !o.fillMedia()) m.append(plain(QStringLiteral("points"), QStringLiteral("Edit points"), nullptr, !o.isLocked()));
            m.append(line);
        }
        m.append(plain(QStringLiteral("cut"), QStringLiteral("Cut"), "Ctrl+X", changeable(e)));
        m.append(plain(QStringLiteral("copy"), QStringLiteral("Copy"), "Ctrl+C"));
        m.append(plain(QStringLiteral("paste"), QStringLiteral("Paste"), "Ctrl+V", e->canPaste()));
        add(arrange(), 0, 2); m.append(line);
        add(arrange(), 2, 6); m.append(line);
        add(arrange(), 6, 9); m.append(line);
        add(style(), 0, style().size());
    }
    if (under.size() > 1) {
        QVariantList l;
        for (const auto &o : under) { auto i = plain(QStringLiteral("select:") + o.id(), titleOf(o)); i.insert(QStringLiteral("checked"), e->selection().contains(o.id())); l.append(i); }
        m.append(line);
        m.append(QVariantMap{{QStringLiteral("title"), QStringLiteral("Select")}, {QStringLiteral("enabled"), true}, {QStringLiteral("items"), l}});
    }
    return m;
}
void choose(const QString &id, E *e)
{
    if (!e) return;
    const auto one = [&] { const auto l = e->selected(); return l.size() == 1 ? l.first().id() : QString(); };
    if (id == u"paste") { e->paste(); e->commit(); }
    else if (id == u"copy") e->copy();
    else if (id == u"cut") { e->cut(); e->commit(); }
    else if (id == u"all") e->selectAll();
    else if (id == u"type") e->beginTyping(one());
    else if (id == u"points") e->setTool(E::Tool::Points, one());
    else if (id.startsWith(u"select:")) e->select({id.mid(7)});
    else run(id, e);
}
} // namespace commands

// MARK: The editor in front
EditorFocus *EditorFocus::one = nullptr;
EditorFocus::EditorFocus(AppContext *c, QObject *parent) : QObject(parent), context(c)
{
    one = this;
    connect(qGuiApp, &QGuiApplication::focusWindowChanged, this, &EditorFocus::update);
    // Keys belong to the canvas first while it has them.
    c->ui()->keysFirst = [this](const KeyShortcut &s, bool typing) {
        const auto *w = qobject_cast<QQuickWindow *>(QGuiApplication::focusWindow());
        auto *surface = w ? qobject_cast<SlideSurface *>(w->activeFocusItem()) : nullptr;
        // A window with a theme or a prop has an undo of its own: the keys never reach the open presentation from there.
        if (!typing && !surface && w) for (auto *x : std::as_const(all)) if (x->window() == w && x->editor() && !x->editor()->host->document()) {
            static const KeyShortcut undo("Ctrl+Z"), redo("Ctrl+Y"), again("Ctrl+Shift+Z");
            if (s.matches(undo)) { x->editor()->undo(); return true; }
            if (s.matches(redo) || s.matches(again)) { x->editor()->redo(); return true; }
        }
        return surface && surface->take(s);
    };
}
EditorFocus::~EditorFocus() { if (one == this) one = nullptr; if (context->ui()) context->ui()->keysFirst = {}; }
void EditorFocus::placed(SlideSurface *s) { all.removeAll(s); all.append(s); update(); }
void EditorFocus::gone(SlideSurface *s) { if (all.removeAll(s)) update(); }
void EditorFocus::update()
{
    const QWindow *w = QGuiApplication::focusWindow();
    while (w && w->transientParent()) w = w->transientParent();
    SlideEditor *e = nullptr;
    for (auto *s : std::as_const(all)) if (s->editor() && s->window() && (w ? s->window() == w : s->isVisible())) e = s->editor();
    // Another program is in front: the menu stays as it was.
    if (!w && front && !e) return;
    if (e == front && hasEditor == (e != nullptr)) return;
    front = e; hasEditor = e;
    QList<UIRegistry::Item> items;
    if (e) for (const auto &c : commands::all()) items.append({c.title, c.key, [this, title = c.title] { commands::run(title, front); }, [this, title = c.title] { const auto *i = commands::find(title); return front && i && front->hasSlide() && i->enabled(front); }});
    context->ui()->setMenu(QStringLiteral("Object"), QStringLiteral("editor"), items);
}

} // namespace amvon::editor
