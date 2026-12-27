#include "QuickEdit.h"
#include "Render/ElementStyle.h"
#include <QHoverEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QtMath>
#include <cmath>

namespace amvon::editor {

static QUrl page(const char *name) { return QUrl(QStringLiteral("qrc:/qt/qml/Amvon/EditorUI/%1.qml").arg(QLatin1String(name))); }

// MARK: The slide
std::optional<ProElement> QuickSurface::hit(const QPointF &v) const
{
    if (!e) return std::nullopt;
    const QPointF p = toSlide(v);
    const double near_ = 6 / k;
    QSet<QString> ids;
    for (const auto &x : wordBoxes(e->slide())) ids.insert(x.id());
    QList<ProElement> list;
    for (auto i = e->elements().crbegin(); i != e->elements().crend(); ++i) if (ids.contains(i->id())) list.append(*i);
    for (const auto &x : list) {
        const QPointF q = placed(x).inverted().map(p);
        for (const auto &line : TextLayout(x).lines()) if (line.rect.adjusted(-near_, -near_, near_, near_).contains(q)) return x;
    }
    for (const auto &x : list) if (covers(x, p, 0)) return x;
    return std::nullopt;
}
void QuickSurface::begin(const QString &id)
{
    if (!e) return;
    e->beginTyping(id);
    auto *t = e->typing();
    if (!t || t->id != id) return;
    t->onKey = [this](int key, Qt::KeyboardModifiers m) { return takes(key, m); };
    if (!hasActiveFocus()) forceActiveFocus(Qt::OtherFocusReason);
    refresh();
}
void QuickSurface::step(int d)
{
    const auto list = e ? wordBoxes(e->slide()) : QList<ProElement>();
    if (list.isEmpty()) return;
    int at = -1;
    if (e->typing()) for (int i = 0; i < list.size(); ++i) if (list[i].id() == e->typing()->id) at = i;
    const int n = int(list.size());
    begin(list[at < 0 ? (d > 0 ? 0 : n - 1) : (at + d + n) % n].id());
}
bool QuickSurface::take(const KeyShortcut &s)
{
    static const KeyShortcut close("Ctrl+W");
    if (!s.matches(close)) return false;
    emit escaped();
    return true;
}
bool QuickSurface::takes(int key, Qt::KeyboardModifiers m)
{
    if (m & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) return false;
    if (key == Qt::Key_Tab) { step(m & Qt::ShiftModifier ? -1 : 1); return true; }
    if (key == Qt::Key_Backtab) { step(-1); return true; }
    return false;
}
void QuickSurface::keyPressEvent(QKeyEvent *event)
{
    if (e && e->typing()) { event->setAccepted(typingKey(event)); return; }
    const auto m = event->modifiers() & ~(Qt::KeypadModifier | Qt::GroupSwitchModifier);
    if (takes(event->key(), m)) return;
    if (!m && event->key() == Qt::Key_Escape) { emit escaped(); return; }
    if (!m && (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)) { step(1); return; }
    if (e && m & Qt::ControlModifier && !(m & Qt::AltModifier)) {
        const QString c = KeyShortcut(*event).character();
        if (c == u"Z") { if (m & Qt::ShiftModifier) e->redo(); else e->undo(); return; }
        if (c == u"Y" && !(m & Qt::ShiftModifier)) { e->redo(); return; }
    }
    event->ignore();
}
void QuickSurface::mousePressEvent(QMouseEvent *event)
{
    event->accept();
    forceActiveFocus(Qt::MouseFocusReason);
    if (!e || event->button() == Qt::MiddleButton) return;
    const QPointF v = event->position();
    const auto x = hit(v);
    if (!x) { e->endTyping(); refresh(); return; }
    begin(x->id());
    auto *t = e->typing();
    if (!t) return;
    if (event->button() == Qt::RightButton) {
        const int at = positionAt(v);
        if (!t->hasSelection() || at < t->selectionStart() || at > t->selectionStart() + t->selectionLength()) t->select(at, at);
        emit menuWanted(v, {});
        return;
    }
    // The same press goes on in the text: dragging selects letters, a second click a word.
    if (!typingPress(v, countClicks(v, ulong(event->timestamp())), event->modifiers())) { const int at = positionAt(v); t->select(at, at); }
}
void QuickSurface::mouseMoveEvent(QMouseEvent *event) { event->accept(); if (isSelecting) typingDrag(event->position()); }
void QuickSurface::hoverMoveEvent(QHoverEvent *event) { const auto x = hit(event->position()); hover(x ? x->id() : QString()); }
void QuickSurface::hover(const QString &id)
{
    if (id == hovered) return;
    hovered = id;
    if (id.isEmpty()) unsetCursor(); else setCursor(Qt::IBeamCursor);
    touch();
}
void QuickSurface::layoutSlide() { corner = {}; k = qMax(0.02, width() / slideSize().width()); if (e) e->setZoom(k); }
void QuickSurface::paintOver(QPainter *p)
{
    if (!e || !e->hasSlide()) return;
    paintWords(p);
    const auto frame = [&](const QString &id) { if (const auto *x = e->element(id)) { QPainterPath r; r.addRect(rectOf(*x)); outline(p, (placed(*x) * placement()).map(r), color("ink")); } };
    const QString typed = e->typing() ? e->typing()->id : QString();
    if (!hovered.isEmpty() && hovered != typed) { p->save(); p->setOpacity(0.45); frame(hovered); p->restore(); }
    if (!typed.isEmpty()) frame(typed);
}

// MARK: The panel
QuickEdit::QuickEdit(AppContext *c, QObject *parent) : QObject(parent), context(c) {}
QuickEdit::~QuickEdit() { delete bag; }

QuickEdit::Place QuickEdit::layout(const QRectF &place, const ProSize &s, const QRectF &room)
{
    const double ratio = qMax(0.05, s.height / qMax(1.0, s.width)), most = qMin(room.width() - 2 * edge, (room.height() - head - edge) / ratio);
    const double w = std::round(qMax(120.0, qMin(qMax(place.width() * 1.4, 480.0), most))), h = std::round(w * ratio);
    QRectF f(place.x() - edge, place.y() - head, w + 2 * edge, h + head + edge);
    f.moveLeft(qMax(room.left(), qMin(f.left(), room.right() - f.width())));
    f.moveTop(qMax(room.top(), qMin(f.top(), room.bottom() - f.height())));
    return {f, {w, h}};
}
void QuickEdit::open(const QString &id, PresentationDocument *doc, const QRectF &place, const QRectF &room, QQuickWindow *window)
{
    if (!doc || !window) return;
    if (panel && cue == id && document == doc) { if (view) view->forceActiveFocus(Qt::OtherFocusReason); return; }
    close();
    auto *engine = qmlEngine(window);
    if (!engine) engine = qobject_cast<QQmlEngine *>(context->property("engine").value<QObject *>());
    const auto &steps = doc->sequence();
    qsizetype n = 0;
    while (n < steps.size() && steps[n].cue.id() != id) ++n;
    auto *editor = new SlideEditor(context, new DocumentHost(doc), id);
    if (!engine || n == steps.size() || editor->slideID() != id) { delete editor; return; }
    // Up and down it may lie over the bars. Where the slides have too little room, the whole window is taken.
    const QRectF whole(QPointF(), QSizeF(window->size())), tall = QRectF(room.x(), 0, room.width(), whole.height()).intersected(whole);
    const auto at = layout(place, editor->slide().size(), tall.width() >= 380 && tall.height() >= 320 ? tall : whole);
    const QString group = steps[n].group.name(), title = QStringLiteral("Slide %1").arg(n + 1) + (group.isEmpty() ? QString() : QStringLiteral(" · ") + group);
    QQmlComponent component(engine, page("QuickEditPanel"));
    auto *p = component.createWithInitialProperties({{"parent", QVariant::fromValue(window->contentItem())}, {"x", at.frame.x()}, {"y", at.frame.y()}, {"slideWidth", at.slide.width()}, {"slideHeight", at.slide.height()}, {"title", title}, {"editor", QVariant::fromValue(editor)}});
    if (!p) { for (const auto &x : component.errors()) qWarning().noquote() << x.toString(); delete editor; return; }
    p->setParent(window);
    editor->setParent(p);
    before = window->activeFocusItem();
    panel = p; document = doc; cue = id;
    view = p->property("surface").value<QuickSurface *>();
    QMetaObject::invokeMethod(p, "open");
    connect(p, SIGNAL(closeWanted()), this, SLOT(close()));
    if (const auto l = wordBoxes(editor->slide()); view && !l.isEmpty()) view->begin(l.first().id());
    // Another song, another mode or the end of the slide end the panel too.
    bag = new QObject;
    connect(context->documents(), &DocumentStore::currentChanged, bag, [this] { if (context->documents()->current() != document) close(); });
    connect(context->ui(), &UIRegistry::modeChanged, bag, [this] { if (context->ui()->mode() != u"show") close(); });
    connect(doc, &PresentationDocument::contentChanged, bag, [this] {
        if (document) for (const auto &c : document->content().cues) if (c.id() == cue && c.slide()) return;
        close();
    }, Qt::QueuedConnection);
    connect(window, &QWindow::visibleChanged, bag, [this](bool on) { if (!on) close(); });
}
void QuickEdit::close()
{
    if (!panel) return;
    QObject *p = std::exchange(panel, nullptr);
    if (bag) { bag->disconnect(); std::exchange(bag, nullptr)->deleteLater(); }
    auto *v = std::exchange(view, nullptr).data();
    if (v && v->editor()) { v->editor()->endTyping(); v->editor()->flush(); }
    // The keys go back to the slides, so Space shows the next one again.
    if (v && v->hasActiveFocus() && before) before->forceActiveFocus(Qt::OtherFocusReason);
    connect(p, SIGNAL(closed()), p, SLOT(deleteLater()));
    QMetaObject::invokeMethod(p, "close");
}

// MARK: Windows
void SlideWindows::open(const QString &title, const ProSlide &slide, std::function<void(const ProSlide &)> save)
{
    all.removeIf([](const Entry &x) { return !x.window || !x.editor; });
    // The same slide twice would let one window write over the work of the other.
    for (const auto &x : all) if (x.title == title && x.editor->slide() == slide) { x.window->raise(); x.window->requestActivate(); return; }
    if (!context->ui()->newWindow) return;
    auto *editor = new SlideEditor(context, new SingleHost(title, slide, std::move(save)));
    auto *w = context->ui()->newWindow(title, page("SlideWindow"), {{"editor", QVariant::fromValue(editor)}});
    if (!w) { delete editor; return; }
    editor->setParent(w);
    w->setMinimumSize({760, 460});
    connect(w, &QWindow::visibleChanged, editor, [editor](bool on) { if (!on) editor->finish(); });
    all.append({w, editor, title});
}

} // namespace amvon::editor
