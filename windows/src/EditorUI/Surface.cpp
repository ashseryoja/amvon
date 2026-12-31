#include "Surface.h"
#include "Commands.h"
#include "Design/Fonts.h"
#include "Render/SlideThumbnail.h"
#include <QClipboard>
#include <QGuiApplication>
#include <QInputMethod>
#include <QInputMethodEvent>
#include <QMetaProperty>
#include <QPainter>
#include <QQuickWindow>
#include <QSGClipNode>
#include <QSGImageNode>
#include <QSGRectangleNode>
#include <QStyleHints>
#include <QThreadPool>
#include <algorithm>
#include <cmath>

namespace amvon::editor {

// MARK: Drawing the slide
SlideDrawing drawing(const ProSlide &s, const QString &without, AppContext *context)
{
    SlideDrawing d{LiveValues(context).withTimers(s), without, {}};
    for (const auto &e : d.slide.elements()) if (const auto m = e.fillMedia()) if (const auto u = m->url(); u && !d.files.contains(*u)) d.files.insert(*u, context->resolve(*m).value_or(QString()));
    return d;
}
QImage SlideDrawing::draw(const QSizeF &full, const QRectF &region, double density) const
{
    const QSize px(qMax(1, qRound(region.width() * density)), qMax(1, qRound(region.height() * density)));
    QImage out(px, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    SlideRenderer r;
    r.hidesText = [id = without](const ProElement &e) { return !id.isEmpty() && e.id() == id; };
    r.image = [f = files](const ProMedia &m) {
        const auto u = m.url();
        const QString path = u ? f.value(*u) : QString();
        const QImage i = path.isEmpty() ? QImage() : ImageCache::shared().image(path);
        return i.isNull() && u ? missingPicture(u->fileName()) : i;
    };
    QPainter p(&out);
    p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
    p.translate(-region.topLeft() * density);
    p.setClipRect(QRectF(QPointF(), full * density));
    r.draw(slide, &p, full * density);
    return out;
}
QImage missingPicture(const QString &name)
{
    QImage i(960, 540, QImage::Format_ARGB32_Premultiplied);
    i.fill(QColor::fromRgbF(0.13f, 0.13f, 0.13f));
    QPainter p(&i);
    p.setRenderHint(QPainter::Antialiasing);
    QPen edge(QColor::fromRgbF(1, 1, 1, 0.35f), 4);
    edge.setDashPattern({6, 4});
    p.setPen(edge);
    p.drawRect(QRectF(6, 6, 948, 528));
    const auto line = [&](const QString &text, double y, int size, float strength) {
        QFont f(Fonts::text());
        f.setPixelSize(size); f.setWeight(QFont::Medium);
        p.setFont(f);
        p.setPen(QColor::fromRgbF(1, 1, 1, strength));
        p.drawText(QRectF(60, y, 840, size * 1.4), Qt::AlignCenter, QFontMetricsF(f).elidedText(text, Qt::ElideMiddle, 840));
    };
    line(QStringLiteral("File not found"), 208, 44, 0.95f);
    line(name, 293, 30, 0.6f);
    return i;
}
void outline(QPainter *p, const QPainterPath &path, const QColor &ink, bool dashed, double width)
{
    QPen pen(QColor::fromRgbF(0, 0, 0, 0.55f), width + 2, Qt::SolidLine, Qt::FlatCap, Qt::RoundJoin);
    p->strokePath(path, pen);
    pen.setColor(ink); pen.setWidthF(width);
    if (dashed) pen.setDashPattern({4 / width, 3 / width});
    p->strokePath(path, pen);
}
void checker(QPainter *p, const QRectF &r, const QColor &ground, const QColor &cell)
{
    static QImage tile;
    static QColor a, b;
    if (tile.isNull() || a != ground || b != cell) {
        a = ground; b = cell;
        tile = QImage(20, 20, QImage::Format_ARGB32_Premultiplied);
        tile.fill(ground);
        QPainter t(&tile);
        t.fillRect(0, 0, 10, 10, cell); t.fillRect(10, 10, 10, 10, cell);
    }
    p->save();
    p->setBrushOrigin(r.topLeft());
    p->fillRect(r, QBrush(tile));
    p->restore();
}

// MARK: Life
SlideSurface::SlideSurface(QQuickItem *parent) : QQuickItem(parent)
{
    setFlag(ItemHasContents);
    setClip(true);
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton | Qt::MiddleButton);
    setAcceptHoverEvents(true);
    setActiveFocusOnTab(true);
    connect(&caret, &QTimer::timeout, this, &SlideSurface::blink);
    // Whoever comes back from another program may have saved a picture there, or brought back a missing one.
    connect(Thumbnails::shared(), &Thumbnails::replaced, this, &SlideSurface::lookAgain);
    if (qGuiApp) connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState s) {
        if (s != Qt::ApplicationActive || !e) return;
        const auto &l = e->elements();
        if (std::any_of(l.cbegin(), l.cend(), [](const ProElement &x) { return x.fillMedia().has_value(); })) lookAgain();
    });
}
SlideSurface::~SlideSurface() { if (auto *f = EditorFocus::shared()) f->gone(this); }
void SlideSurface::setEditor(SlideEditor *v)
{
    if (v == e) return;
    if (e) e->disconnect(this);
    e = v;
    if (e) {
        connect(e, &SlideEditor::slideChanged, this, &SlideSurface::refresh);
        connect(e, &SlideEditor::selectionChanged, this, &SlideSurface::refresh);
        connect(e, &SlideEditor::toolChanged, this, &SlideSurface::refresh);
        connect(e, &SlideEditor::copiedStyleChanged, this, &SlideSurface::typed);
        connect(e, &SlideEditor::typed, this, [this] { startCaret(); touch(); emit typed(); updateInputMethod(Qt::ImQueryInput | Qt::ImCursorRectangle); });
        connect(e, &SlideEditor::typingChanged, this, [this] {
            const bool on = e && e->isTyping();
            if (!on) { QGuiApplication::inputMethod()->reset(); isSelecting = false; }
            setFlag(ItemAcceptsInputMethod, on);
            switches = true;
            if (on && window()) forceActiveFocus();
            startCaret();
            refresh();
            emit typed();
            updateInputMethod(Qt::ImQueryAll);
        });
    }
    setFlag(ItemAcceptsInputMethod, e && e->isTyping());
    emit editorChanged();
    if (auto *f = EditorFocus::shared()) f->update();
    refresh();
}
void SlideSurface::componentComplete() { QQuickItem::componentComplete(); if (auto *f = EditorFocus::shared(); f && takesCommands()) f->placed(this); refresh(); }
void SlideSurface::itemChange(ItemChange change, const ItemChangeData &data)
{
    QQuickItem::itemChange(change, data);
    if (change == ItemSceneChange || change == ItemVisibleHasChanged) { if (auto *f = EditorFocus::shared(); f && isComponentComplete()) f->update(); }
    if (change == ItemSceneChange || change == ItemDevicePixelRatioHasChanged) refresh();
}
void SlideSurface::geometryChange(const QRectF &now, const QRectF &before) { QQuickItem::geometryChange(now, before); if (now.size() != before.size()) refresh(); }
QSizeF SlideSurface::slideSize() const { const auto s = e ? e->slide().size() : ProSize(); return {qMax(1.0, s.width), qMax(1.0, s.height)}; }
void SlideSurface::refresh()
{
    layoutSlide();
    // On whole pixels: the slide is a picture, the words being typed are drawn, and both have to lie on each other.
    const double d = density();
    corner = {std::round(corner.x() * d) / d, std::round(corner.y() * d) / d};
    refreshed();
    dirtyOver = true;
    polish();
    update();
}
void SlideSurface::touch() { dirtyOver = true; polish(); update(); }
QColor SlideSurface::color(const char *name) const
{
    if (design) if (const auto v = design->property(name); v.isValid()) return v.value<QColor>();
    // Tests have no design around them.
    static const QHash<QByteArray, float> strengths{{"ink", 1.f}, {"ink2", .8f}, {"ink3", .58f}, {"ink4", .34f}, {"line", .08f}, {"line2", .16f}, {"line3", .4f}, {"raised", .07f}, {"hover", .06f}, {"warn", .9f}};
    if (qstrcmp(name, "guide") == 0) return QColor::fromRgbF(0.32f, 0.72f, 1);
    if (const auto s = strengths.constFind(name); s != strengths.constEnd()) return QColor::fromRgbF(1, 1, 1, *s);
    return Qt::black;
}
double SlideSurface::density() const { return window() ? window()->effectiveDevicePixelRatio() : 1; }

// MARK: Pictures
void SlideSurface::requestPicture(bool now)
{
    if (!e || !e->hasSlide()) { picture = {}; shown = {}; newPicture = true; return; }
    const QRectF r = slideRect(), seen = r.intersected(boundingRect());
    if (seen.isEmpty()) return;
    const bool coarse = isBusy() && slowest > 0.02;
    const Key want{e->slide(), e->typing() ? e->typing()->id : QString(), seen.translated(-r.topLeft()), r.size(), coarse ? 1.0 : density()};
    if ((want == shown && !isStale) || (isDrawing && want == asked && !now)) return;
    if (isDrawing && !now) return; // asked for again when the one being drawn is ready
    asked = want; isStale = false;
    const auto job = drawing(want.slide, want.without, e->context);
    if (now) {
        QElapsedTimer t;
        t.start();
        const auto i = job.draw(want.full, want.region, want.density);
        took(want, i, double(t.nsecsElapsed()) / 1e9);
        return;
    }
    isDrawing = true;
    QPointer<SlideSurface> me(this);
    QThreadPool::globalInstance()->start([me, job, want] {
        QElapsedTimer t;
        t.start();
        const auto i = job.draw(want.full, want.region, want.density);
        const double s = double(t.nsecsElapsed()) / 1e9;
        QMetaObject::invokeMethod(qApp, [me, want, i, s] {
            if (!me) return;
            me->isDrawing = false;
            // The words moved to another layer meanwhile: this one would show them twice or not at all.
            if (want.without == (me->e && me->e->typing() ? me->e->typing()->id : QString())) me->took(want, i, s);
            me->polish();
        });
    }, 1);
}
void SlideSurface::took(const Key &key, const QImage &image, double seconds)
{
    shown = key; picture = image; newPicture = true;
    slowest = qMax(seconds, slowest * 0.9);
    update();
}
void SlideSurface::updatePolish()
{
    // Another slide is there in the same frame as its frame and its numbers. Before the page has its size nothing can be drawn.
    requestPicture(isDirect || switches || picture.isNull());
    if (!size().isEmpty()) switches = false;
    if (!dirtyOver) return;
    dirtyOver = false;
    const double d = density();
    const QSize px = (size() * d).toSize();
    if (px.isEmpty()) { over = {}; newOver = true; return; }
    // A new one each time: the scene graph may still be reading the last.
    over = QImage(px, QImage::Format_ARGB32_Premultiplied);
    over.setDevicePixelRatio(d);
    over.fill(Qt::transparent);
    QPainter p(&over);
    p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
    paintOver(&p);
    p.end();
    newOver = true;
    update();
}
QImage SlideSurface::snapshot(double d)
{
    const bool was = isDirect;
    isDirect = true; dirtyOver = true;
    updatePolish();
    isDirect = was;
    QImage out((size() * d).toSize(), QImage::Format_ARGB32_Premultiplied);
    out.setDevicePixelRatio(d);
    out.fill(color("bg"));
    QPainter p(&out);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    const QRectF r = slideRect(), seen = r.intersected(boundingRect());
    if (e && e->hasSlide() && !e->slide().drawsBackground()) checker(&p, seen, color("bg"), color("raised"));
    if (!picture.isNull()) p.drawImage(QRectF(shown.region.translated(r.topLeft())), picture, picture.rect());
    p.drawImage(QPointF(), over);
    return out;
}
namespace {
struct Nodes : QSGNode {
    QSGNode *ground = nullptr;
    QSGImageNode *tiles = nullptr, *slide = nullptr, *over = nullptr;
    QSGTransformNode *turn = nullptr;
    QSGRectangleNode *edge = nullptr, *caret = nullptr;
    bool hasCaret = false;
};
}
/// `scale`: pixels of the picture for one point.
static QImage rounded(QImage i, double radius, double scale)
{
    if (radius <= 0 || i.isNull()) return i;
    if (i.format() != QImage::Format_ARGB32_Premultiplied) i = i.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    i.setDevicePixelRatio(1);
    const QRectF all(i.rect());
    QPainterPath corners;
    corners.addRect(all); corners.addRoundedRect(all, radius * scale, radius * scale);
    QPainter p(&i);
    p.setRenderHint(QPainter::Antialiasing);
    p.setCompositionMode(QPainter::CompositionMode_DestinationOut);
    p.fillPath(corners, Qt::black);
    return i;
}
QSGNode *SlideSurface::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    auto *n = static_cast<Nodes *>(old);
    const auto image = [&](QSGImageNode *&node) {
        if (node) return;
        node = window()->createImageNode();
        node->setOwnsTexture(true); node->setFiltering(QSGTexture::Linear);
        node->setTexture(window()->createTextureFromImage(QImage(1, 1, QImage::Format_ARGB32_Premultiplied)));
        node->setRect(QRectF());
        n->appendChildNode(node);
    };
    if (!n) {
        n = new Nodes;
        image(n->tiles); image(n->slide); image(n->over);
        n->turn = new QSGTransformNode;
        n->edge = window()->createRectangleNode(); n->edge->setColor(QColor::fromRgbF(0, 0, 0, 0.55f));
        n->caret = window()->createRectangleNode(); n->caret->setColor(color("ink"));
        n->turn->appendChildNode(n->edge); n->turn->appendChildNode(n->caret);
        n->appendChildNode(n->turn);
        newPicture = newOver = true;
    }
    const QRectF r = slideRect(), seen = r.intersected(boundingRect());
    const bool clear = e && e->hasSlide() && !e->slide().drawsBackground() && !seen.isEmpty();
    if (clear && n->tiles->rect().size() != seen.size()) {
        const double d = density();
        QImage t((seen.size() * d).toSize().expandedTo({1, 1}), QImage::Format_ARGB32_Premultiplied);
        t.setDevicePixelRatio(d);
        QPainter p(&t);
        checker(&p, QRectF(QPointF(), seen.size()), color("bg"), color("raised"));
        p.end();
        t.setDevicePixelRatio(1);
        n->tiles->setTexture(window()->createTextureFromImage(rounded(t, round, d)));
    }
    n->tiles->setRect(clear ? seen : QRectF());
    if (newPicture) { if (!picture.isNull()) n->slide->setTexture(window()->createTextureFromImage(shown.region.size() == shown.full ? rounded(picture, round, shown.density) : picture)); newPicture = false; }
    // The last picture stands in while one for another zoom is drawn.
    const double f = shown.full.width() > 0 ? r.width() / shown.full.width() : 1;
    n->slide->setRect(picture.isNull() ? QRectF() : QRectF(r.topLeft() + shown.region.topLeft() * f, shown.region.size() * f));
    if (newOver) { if (!over.isNull()) { auto o = over; o.setDevicePixelRatio(1); n->over->setTexture(window()->createTextureFromImage(o)); } newOver = false; }
    n->over->setRect(over.isNull() ? QRectF() : boundingRect());
    QRectF c;
    if (e && e->typing() && caretOn && hasActiveFocus() && !e->typing()->hasSelection()) {
        c = e->typing()->layout().layout.cursorAt(e->typing()->caretShown());
        QTransform t = typingPlace() * placement();
        n->turn->setMatrix(QMatrix4x4(t));
        const double w = 2 / k;
        c = QRectF(c.x() - w / 2, c.y(), w, c.height());
    }
    n->caret->setRect(c);
    n->edge->setRect(c.isEmpty() ? c : c.adjusted(-1 / k, -1 / k, 1 / k, 1 / k));
    return n;
}

// MARK: Caret
void SlideSurface::startCaret()
{
    caretOn = true;
    const int flash = QGuiApplication::styleHints()->cursorFlashTime();
    if (e && e->isTyping() && hasActiveFocus() && flash > 1) caret.start(flash / 2); else caret.stop();
    update();
}
void SlideSurface::blink() { caretOn = !caretOn; update(); }
void SlideSurface::focusInEvent(QFocusEvent *event) { QQuickItem::focusInEvent(event); startCaret(); if (auto *f = EditorFocus::shared()) f->update(); }
void SlideSurface::focusOutEvent(QFocusEvent *event) { QQuickItem::focusOutEvent(event); startCaret(); }
void SlideSurface::mouseUngrabEvent() { isSelecting = false; }

// MARK: The words
QTransform SlideSurface::typingPlace() const
{
    const auto o = e->typing()->element();
    const QPointF c = rectOf(o).center();
    return QTransform().translate(c.x(), c.y()).rotate(o.rotation()).translate(-c.x(), -c.y());
}
void SlideSurface::paintWords(QPainter *p) const
{
    auto *t = e ? e->typing() : nullptr;
    if (!t) return;
    const auto &l = t->layout().layout;
    p->save();
    p->setTransform(typingPlace() * placement(), true);
    if (t->hasSelection()) {
        // Grey on black and on white alike.
        for (const auto &r : l.selection(t->selectionStart(), t->selectionLength())) { p->fillRect(r, QColor::fromRgbF(0, 0, 0, 0.3f)); p->fillRect(r, QColor::fromRgbF(1, 1, 1, 0.38f)); }
    }
    if (!t->shown().isEmpty()) l.draw(p);
    // Markers of lists stand beside the words.
    int number = 0;
    const auto words = t->shown();
    const auto lines = l.lines();
    for (const auto &[from, length] : words.paragraphs()) {
        const auto s = words.styleAt(from);
        if (!s.paragraph.list) { number = 0; continue; }
        auto look = s;
        look.paragraph = {};
        look.character.size *= l.scale;
        const RichText mark(RichText::marker(*s.paragraph.list, qMax(1, s.paragraph.list->start) + number++), look);
        const TextLayout m(mark, 1e5);
        const auto drawn = m.lines();
        for (const auto &line : lines) if (line.from == from && !drawn.isEmpty()) {
            p->save();
            p->translate(line.rect.left() - drawn.first().rect.width() - 0.25 * look.character.size, line.baseline - drawn.first().baseline);
            m.draw(p);
            p->restore();
            break;
        }
    }
    p->restore();
}
QVariant SlideSurface::cursorPosition() const { return e && e->typing() ? QVariant(e->typing()->caret()) : QVariant(); }
QString SlideSurface::selectedText() const { return e && e->typing() ? e->typing()->text().text.mid(e->typing()->selectionStart(), e->typing()->selectionLength()) : QString(); }
bool SlideSurface::canPaste() const { return e && (e->typing() ? TypingSession::canPaste(e->board.read()) : e->canPaste()); }
void SlideSurface::copy() { if (!e) return; if (auto *t = e->typing()) { if (auto *m = t->copied()) e->board.write(m); } else e->copy(); }
void SlideSurface::cut()
{
    if (!e) return;
    if (auto *t = e->typing()) { if (auto *m = t->copied()) { e->board.write(m); t->insert(QString()); } }
    else { e->cut(); e->commit(); }
}
void SlideSurface::paste() { if (!e) return; if (auto *t = e->typing()) t->paste(e->board.read()); else { e->paste(); e->commit(); } }
void SlideSurface::selectAll() { if (!e) return; if (auto *t = e->typing()) t->selectAll(); else e->selectAll(); }
int SlideSurface::positionAt(const QPointF &v) const
{
    auto *t = e ? e->typing() : nullptr;
    return t ? qBound(0, t->layout().layout.positionAt(typingPlace().inverted().map(toSlide(v))), t->length()) : 0;
}
void SlideSurface::leaveTyping() { if (e) e->endTyping(); }

bool SlideSurface::typingKey(QKeyEvent *event)
{
    auto *t = e ? e->typing() : nullptr;
    if (!t) return false;
    using S = TypingSession::Step;
    const auto mods = event->modifiers() & ~(Qt::KeypadModifier | Qt::GroupSwitchModifier);
    const bool shift = mods & Qt::ShiftModifier, ctrl = mods & Qt::ControlModifier, alt = mods & Qt::AltModifier;
    const int key = event->key();
    if (t->onKey && t->onKey(key, mods)) return true;
    switch (key) {
    case Qt::Key_Escape: leaveTyping(); return true;
    case Qt::Key_Left: case Qt::Key_Right:
        if (alt) return false;
        if (!ctrl) t->moveSideways(key == Qt::Key_Right, shift);
        else {
            const auto p = t->paragraphAt(t->caret());
            t->move(S::Word, (key == Qt::Key_Right) != t->text().text.mid(p.first, p.second).isRightToLeft(), shift);
        }
        return true;
    case Qt::Key_Up: case Qt::Key_Down:
        if (alt) return false;
        if (ctrl) t->move(S::Paragraph, key == Qt::Key_Down, shift); else t->moveLine(key == Qt::Key_Down ? 1 : -1, shift);
        return true;
    case Qt::Key_PageUp: case Qt::Key_PageDown: t->moveLine(key == Qt::Key_PageDown ? 1000 : -1000, shift); return true;
    case Qt::Key_Home: case Qt::Key_End: t->move(ctrl ? S::All : S::Line, key == Qt::Key_End, shift); return true;
    case Qt::Key_Backspace:
        if (alt) { if (shift) e->redo(); else e->undo(); } else t->erase(ctrl ? S::Word : S::Letter, false);
        return true;
    case Qt::Key_Delete: if (shift && !ctrl) cut(); else t->erase(ctrl ? S::Word : S::Letter, true); return true;
    case Qt::Key_Insert: if (ctrl) copy(); else if (shift) paste(); return true;
    case Qt::Key_Return: case Qt::Key_Enter: if (ctrl || alt) return false; t->insert(QStringLiteral("\n")); return true;
    case Qt::Key_Tab: if (ctrl || alt) return false; t->insert(QStringLiteral("\t")); return true;
    case Qt::Key_Backtab: return true;
    default: break;
    }
    if (ctrl && !alt) {
        const KeyShortcut s(*event);
        const QString c = s.character();
        if (c == u"A" && !shift) t->selectAll();
        else if (c == u"C") { if (shift) e->copyStyle(); else copy(); }
        else if (c == u"X" && !shift) cut();
        else if (c == u"V") { if (shift) commands::run(QStringLiteral("Paste style"), e); else paste(); }
        else if (c == u"Z") { if (shift) e->redo(); else e->undo(); }
        else if (c == u"Y" && !shift) e->redo();
        else return false;
        return true;
    }
    // AltGr types letters with Ctrl and Alt held.
    const QString words = event->text();
    if (words.isEmpty() || (alt && !ctrl
#ifdef Q_OS_MACOS
        && false
#endif
        )) return false;
    if (!words.at(0).isPrint() && !words.at(0).isHighSurrogate() && words.at(0) != QChar(0x200D) && words.at(0) != QChar(0x200C)) return false;
    t->insert(words);
    return true;
}
int SlideSurface::countClicks(const QPointF &v, ulong time)
{
    const auto *h = QGuiApplication::styleHints();
    const bool again = clicks > 0 && time - lastTime < ulong(h->mouseDoubleClickInterval()) && distance(v, lastClick) < h->mouseDoubleClickDistance();
    clicks = again ? clicks + 1 : 1;
    lastClick = v; lastTime = time;
    return clicks;
}
bool SlideSurface::typingPress(const QPointF &v, int n, Qt::KeyboardModifiers m)
{
    auto *t = e ? e->typing() : nullptr;
    if (!t || !covers(t->element(), toSlide(v), 0)) return false;
    QGuiApplication::inputMethod()->commit();
    const int at = positionAt(v);
    grabKind = 1 + (n - 1) % 3;
    if (m & Qt::ShiftModifier) { grabKind = 1; t->select(t->anchor(), at); grabbed = {t->anchor(), 0}; }
    else {
        grabbed = grabKind == 1 ? std::pair(at, 0) : grabKind == 2 ? t->wordAt(at) : t->paragraphAt(at);
        t->select(grabbed.first, grabbed.first + grabbed.second);
    }
    isSelecting = true;
    startCaret();
    return true;
}
void SlideSurface::typingDrag(const QPointF &v)
{
    auto *t = e ? e->typing() : nullptr;
    if (!t || !isSelecting) return;
    const int at = positionAt(v);
    if (grabKind == 1) { t->select(grabbed.first, at); return; }
    const auto here = grabKind == 2 ? t->wordAt(at) : t->paragraphAt(at);
    const int a = grabbed.first, b = a + grabbed.second;
    if (here.first < a) t->select(b, here.first); else t->select(a, qMax(b, here.first + here.second));
}

// MARK: Input methods
void SlideSurface::inputMethodEvent(QInputMethodEvent *event)
{
    auto *t = e ? e->typing() : nullptr;
    if (!t) { event->ignore(); return; }
    if (event->replacementLength() > 0) { const int from = qBound(0, t->caret() + event->replacementStart(), t->length()); t->compose(QString(), 0); t->select(from, qMin(t->length(), from + event->replacementLength())); if (event->commitString().isEmpty()) t->insert(QString()); }
    if (!event->commitString().isEmpty()) { t->compose(QString(), 0); t->insert(event->commitString()); }
    int inside = int(event->preeditString().size());
    for (const auto &a : event->attributes()) if (a.type == QInputMethodEvent::Cursor) inside = a.start;
    t->compose(event->preeditString(), inside);
    event->accept();
}
QVariant SlideSurface::inputMethodQuery(Qt::InputMethodQuery q) const
{
    auto *t = e ? e->typing() : nullptr;
    switch (q) {
    case Qt::ImEnabled: return t != nullptr;
    case Qt::ImHints: return int(Qt::ImhMultiLine);
    default: break;
    }
    if (!t) return QQuickItem::inputMethodQuery(q);
    switch (q) {
    case Qt::ImCursorRectangle: return (typingPlace() * placement()).mapRect(t->layout().layout.cursorAt(t->caretShown()).adjusted(0, 0, 1, 0));
    case Qt::ImAnchorRectangle: return (typingPlace() * placement()).mapRect(t->layout().layout.cursorAt(t->anchor()).adjusted(0, 0, 1, 0));
    case Qt::ImCursorPosition: case Qt::ImAnchorPosition: { const int from = t->paragraphAt(t->caret()).first; return qMax(0, (q == Qt::ImCursorPosition ? t->caret() : t->anchor()) - from); }
    case Qt::ImSurroundingText: { const auto p = t->paragraphAt(t->caret()); return t->text().text.mid(p.first, p.second); }
    case Qt::ImCurrentSelection: return selectedText();
    case Qt::ImTextBeforeCursor: return t->text().text.left(t->caret());
    case Qt::ImTextAfterCursor: return t->text().text.mid(t->caret());
    case Qt::ImFont: return fontbook::font(t->next().character.font, qMax(8.0, t->next().character.size * k));
    default: return QQuickItem::inputMethodQuery(q);
    }
}

} // namespace amvon::editor
