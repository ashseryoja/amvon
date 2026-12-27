#include "SlideEditor.h"
#include <QClipboard>
#include <QDateTime>
#include <QGuiApplication>
#include <QImageReader>
#include <QUrl>
#include <algorithm>

namespace amvon::editor {

std::optional<ProElement> SlideEditor::copiedStyle;

SlideEditor::SlideEditor(AppContext *c, EditorHost *h, const QString &wanted, QObject *parent) : QObject(parent), context(c), host(h), now(ProSize())
{
    h->setParent(this);
    board.read = [] { return QGuiApplication::clipboard()->mimeData(); };
    board.write = [](QMimeData *m) { QGuiApplication::clipboard()->setMimeData(m); };
    list = h->slides();
    const bool known = std::any_of(list.cbegin(), list.cend(), [&](const HostSlide &s) { return s.id == wanted; });
    show(known ? wanted : list.isEmpty() ? QString() : list.first().id);
    connect(h, &EditorHost::changed, this, &SlideEditor::reload);
    poll.setInterval(50);
    connect(&poll, &QTimer::timeout, this, [this] { if (!(QGuiApplication::mouseButtons() & Qt::LeftButton)) commit(); });
    if (auto *app = QCoreApplication::instance()) connect(app, &QCoreApplication::aboutToQuit, this, &SlideEditor::finish);
}
SlideEditor::~SlideEditor() { if (session) session->discard(); }
void SlideEditor::finish() { endTyping(); flush(); host->saveNow(); }

const ProElement *SlideEditor::element(const QString &id) const
{
    for (const auto &e : objects) if (e.id() == id) return &e;
    return nullptr;
}
void SlideEditor::setSlide(const ProSlide &s)
{
    if (s == now) return;
    now = s;
    objects = s.elements();
    emit slideChanged();
}
void SlideEditor::select(const QSet<QString> &ids)
{
    if (ids == picked) return;
    picked = ids;
    if (t == Tool::Points && !picked.contains(outlined)) setTool(Tool::Select);
    emit selectionChanged();
}
QList<ProElement> SlideEditor::selected() const
{
    QList<ProElement> out;
    for (const auto &e : objects) if (picked.contains(e.id())) out.append(e);
    return out;
}
void SlideEditor::setTool(Tool v, const QString &object)
{
    const QString o = v == Tool::Points ? object : QString();
    if (v == t && o == outlined) return;
    if (v != Tool::Select) endTyping();
    t = v; outlined = o;
    emit toolChanged();
}
QString SlideEditor::toolName() const { static const char *const n[]{"select", "pen", "freehand", "points"}; return QString::fromLatin1(n[int(t)]); }
void SlideEditor::setToolName(const QString &n) { setTool(n == u"pen" ? Tool::Pen : n == u"freehand" ? Tool::Freehand : Tool::Select); }

// MARK: Slides
void SlideEditor::show(const QString &id)
{
    endTyping(); flush();
    if (id == shownID && !id.isEmpty()) return;
    shownID = id;
    select({});
    setTool(Tool::Select);
    const auto s = id.isEmpty() ? std::nullopt : host->slide(id);
    now = s ? *s : ProSlide(now.size());
    objects = now.elements();
    emit slideChanged();
}
void SlideEditor::reload()
{
    if (session) session->hostChanged();
    if (const auto fresh = host->slides(); fresh != list) { list = fresh; emit slidesChanged(); }
    if (!pending.isEmpty()) return;
    const auto s = shownID.isEmpty() ? std::nullopt : host->slide(shownID);
    if (!s) {
        if (session) { auto *old = session; session = nullptr; old->discard(); old->deleteLater(); emit typingChanged(); }
        shownID.clear();
        show(list.isEmpty() ? QString() : list.first().id);
        return;
    }
    setSlide(*s);
    QSet<QString> there;
    for (const auto &e : objects) if (picked.contains(e.id())) there.insert(e.id());
    if (there != picked) select(there);
    if (session) {
        if (const auto *e = element(session->id); e && !session->isStale(*e)) return;
        auto *old = session;
        session = nullptr;
        old->discard(); old->deleteLater();
        emit typingChanged();
    }
}
void SlideEditor::addSlide(bool copying)
{
    endTyping(); flush();
    std::optional<ProSlide> s;
    if (copying) s = now;
    else if (const auto old = shownID.isEmpty() ? std::nullopt : host->slide(shownID)) {
        // A new slide starts with the same text boxes, empty, so its look matches its neighbour.
        s = old;
        QList<ProElement> boxes;
        for (auto e : old->elements()) if (isTextBox(e)) { const auto look = RichText::baseStyle(e); RichText().store(e, look); boxes.append(e); }
        s->setElements(boxes);
        if (s->notesRTF()) s->setNotesRTF(std::nullopt);
        if (transition(*s)) setTransition(*s, std::nullopt);
    }
    const QString id = host->insert(s, shownID, copying ? QStringLiteral("Duplicate slide") : QStringLiteral("Add slide"));
    if (!id.isEmpty()) { reload(); show(id); }
}
void SlideEditor::deleteSlide()
{
    endTyping(); flush();
    if (list.size() < 2) return;
    for (qsizetype i = 0; i < list.size(); ++i) if (list[i].id == shownID) {
        const QString gone = shownID, next = list[i == list.size() - 1 ? i - 1 : i + 1].id;
        show(next);
        host->remove({gone});
        return;
    }
}
void SlideEditor::step(int d)
{
    for (qsizetype i = 0; i < list.size(); ++i) if (list[i].id == shownID) { if (i + d >= 0 && i + d < list.size()) show(list[i + d].id); return; }
}

// MARK: Changes
void SlideEditor::apply(const QString &name, const std::function<void(ProSlide &)> &change)
{
    if (shownID.isEmpty()) return;
    if (!pending.isEmpty() && pending != name) commit();
    ProSlide s = now;
    change(s);
    if (s == now) return;
    pending = name;
    setSlide(s);
    if (QGuiApplication::mouseButtons() & Qt::LeftButton) { if (!poll.isActive()) poll.start(); } else commit();
}
void SlideEditor::preview(const QString &name, const ProSlide &s) { pending = name; setSlide(s); }
void SlideEditor::commit()
{
    poll.stop();
    if (pending.isEmpty() || shownID.isEmpty()) return;
    const QString name = std::exchange(pending, QString());
    host->replace(shownID, now, name);
}
void SlideEditor::cancel()
{
    poll.stop();
    pending.clear();
    if (const auto s = shownID.isEmpty() ? std::nullopt : host->slide(shownID)) setSlide(*s);
}
void SlideEditor::applySelected(const QString &name, const std::function<void(ProElement &)> &change, bool includingLocked)
{
    apply(name, [&](ProSlide &s) {
        const auto was = s.elements();
        auto all = was;
        for (auto &e : all) if (picked.contains(e.id()) && (includingLocked || !e.isLocked())) change(e);
        if (all != was) s.setElements(all);
    });
}
void SlideEditor::undo()
{
    if (session) { if (session->canUndo()) { session->undo(); return; } session->save(); }
    flush();
    host->undo();
}
void SlideEditor::redo()
{
    if (session) { if (session->canRedo()) { session->redo(); return; } session->save(); }
    flush();
    host->redo();
}
bool SlideEditor::canUndo() const { return (session && session->canUndo()) || !pending.isEmpty() || host->canUndo(); }
bool SlideEditor::canRedo() const { return (session && session->canRedo()) || host->canRedo(); }

// MARK: Text
QList<ProElement> SlideEditor::written() const
{
    QList<ProElement> all, boxes;
    for (const auto &e : selected()) if (isTextBox(e) || e.rtf()) { all.append(e); if (isTextBox(e)) boxes.append(e); }
    return boxes.isEmpty() ? all : boxes;
}
void SlideEditor::style(const QString &name, const Styling &change, bool paragraphs)
{
    if (session) { session->style(paragraphs, change); return; }
    QSet<QString> ids;
    for (const auto &e : written()) ids.insert(e.id());
    applySelected(name, [&](ProElement &e) { if (ids.contains(e.id())) { restyle(e, change); settle(e); } });
}
void SlideEditor::fit(const std::function<void(TextFit &)> &change)
{
    endTyping();
    applySelected(QStringLiteral("Text size"), [&](ProElement &e) { if (isTextBox(e) || e.rtf()) { TextFit::edit(e, change); settle(e); } });
}
QList<TextStyle> SlideEditor::styles() const
{
    if (session) return session->styles();
    QList<TextStyle> out;
    for (const auto &e : written()) {
        const auto s = RichText::styled(e);
        if (s.isEmpty()) out.append(RichText::baseStyle(e)); else for (const auto &r : s.runs) out.append(r.style);
    }
    return out;
}
static bool all(const QList<TextStyle> &l, bool (*f)(const TextStyle &)) { return std::all_of(l.cbegin(), l.cend(), f); }
void SlideEditor::toggleBold() { const bool on = !all(styles(), letters::isBold); style(QStringLiteral("Bold"), [on](TextStyle &s) { letters::setBold(s, on); }); }
void SlideEditor::toggleItalic() { const bool on = !all(styles(), letters::isItalic); style(QStringLiteral("Italic"), [on](TextStyle &s) { letters::setItalic(s, on); }); }
void SlideEditor::toggleUnderline() { const bool on = !all(styles(), [](const TextStyle &s) { return s.character.underline != 0; }); style(QStringLiteral("Underline"), [on](TextStyle &s) { s.character.underline = on ? 1 : 0; }); }
void SlideEditor::toggleStrike() { const bool on = !all(styles(), [](const TextStyle &s) { return s.character.strike != 0; }); style(QStringLiteral("Strikethrough"), [on](TextStyle &s) { s.character.strike = on ? 1 : 0; }); }
void SlideEditor::resizeText(double k) { style(QStringLiteral("Text size"), [k](TextStyle &s) { letters::setSize(s, rounded(s.character.size * k)); }); }
void SlideEditor::beginTyping(const QString &id, bool all)
{
    const auto *e = element(id);
    if (!e || e->isLocked() || (session && session->id == id)) return;
    endTyping(); flush();
    select({id});
    setTool(Tool::Select);
    e = element(id);
    if (!e) return;
    session = new TypingSession(this, *e, all);
    connect(session, &TypingSession::changed, this, &SlideEditor::typed);
    connect(session, &TypingSession::moved, this, &SlideEditor::typed);
    emit typingChanged();
}
void SlideEditor::endTyping()
{
    if (!session) return;
    auto *s = session;
    s->compose(QString(), 0);
    s->save();
    if (session != s) return;
    session = nullptr;
    s->discard();
    s->deleteLater();
    emit typingChanged();
}

// MARK: Objects
void SlideEditor::insert(const QList<ProElement> &made, const QString &name, bool choose)
{
    endTyping();
    apply(name, [&](ProSlide &s) { s.setElements(s.elements() + made); });
    if (!choose) return;
    QSet<QString> ids;
    for (const auto &e : made) ids.insert(e.id());
    select(ids);
}
ProRect SlideEditor::center(double w, double h) const { const auto z = now.size(); return {rounded((z.width - w) / 2), rounded((z.height - h) / 2), w, h}; }
void SlideEditor::insertText()
{
    const auto e = makeText(QStringLiteral("Text"), center(qMin(900.0, now.size().width * 0.6), 160), freeName(QStringLiteral("Text")));
    insert({e}, QStringLiteral("Add text"));
    beginTyping(e.id(), true);
}
void SlideEditor::insertShape(const ProShape &s, const QString &name)
{
    const double side = qMin(now.size().width, now.size().height) * 0.35;
    double w = side, h = side;
    if (s.kind == ProShape::Kind::Rectangle || s.kind == ProShape::Kind::Rounded) w = side * 1.6;
    if (s.kind == ProShape::Kind::Arrow || s.kind == ProShape::Kind::DoubleArrow) { w = side * 1.6; h = side * 0.7; }
    auto e = makeShape(freeName(name), center(rounded(w), rounded(h)));
    setShape(e, s);
    insert({e}, QStringLiteral("Add shape"));
}
static void drawn(ProElement &e) { e.setFillEnabled(false); e.setStrokeEnabled(true); e.setStrokeWidth(6); e.setStrokeColor(ProColor::white()); }
void SlideEditor::insertLine()
{
    auto e = makeShape(freeName(QStringLiteral("Line")), center(rounded(now.size().width * 0.4), 10));
    drawn(e);
    setPath(e, {corner(0, 0.5), corner(1, 0.5)}, false);
    insert({e}, QStringLiteral("Add line"));
}
void SlideEditor::insertPath(const QList<ProPathPoint> &points, bool closed)
{
    if (points.size() < 2) return;
    const QRectF box = SlideRenderer::path(points, closed, QRectF(0, 0, 1, 1)).boundingRect();
    const ProRect f{box.x(), box.y(), qMax(1.0, box.width()), qMax(1.0, box.height())};
    auto e = makeShape(freeName(QStringLiteral("Path")), f);
    QList<ProPathPoint> unit;
    for (const auto &p : points) unit.append(mapped(p, [&](double x, double y) { return QPointF((x - f.x) / f.width, (y - f.y) / f.height); }));
    if (!closed) drawn(e);
    setPath(e, unit, closed);
    insert({e}, QStringLiteral("Draw path"));
}
QStringList pictureEndings() { return {QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("png"), QStringLiteral("gif"), QStringLiteral("heic"), QStringLiteral("heif"), QStringLiteral("tif"), QStringLiteral("tiff"), QStringLiteral("bmp"), QStringLiteral("webp"), QStringLiteral("svg")}; }
QStringList videoEndings() { return {QStringLiteral("mp4"), QStringLiteral("mov"), QStringLiteral("m4v"), QStringLiteral("avi"), QStringLiteral("mkv"), QStringLiteral("mpg"), QStringLiteral("mpeg"), QStringLiteral("wmv"), QStringLiteral("webm"), QStringLiteral("mts")}; }
std::optional<ProMedia::Content> pictureKind(const QString &path)
{
    const QString e = QFileInfo(path).suffix().toLower();
    if (pictureEndings().contains(e)) return ProMedia::Content::Image;
    if (videoEndings().contains(e)) return ProMedia::Content::Video;
    return std::nullopt;
}
std::optional<ProElement> SlideEditor::objectFor(const QString &path, AppContext *context, const ProSlide &slide, const QString &name, const std::optional<QPointF> &at, bool passing)
{
    const auto kind = pictureKind(path);
    const auto home = kind ? context->workspace()->home(path, passing) : std::nullopt;
    if (!home) return std::nullopt;
    const QImage img = ImageCache::shared().image(*home);
    if (img.isNull()) return std::nullopt;
    QSizeF size = img.size();
    if (*kind == ProMedia::Content::Image) {
        QImageReader r(*home);
        if (const auto s = r.size(); s.isValid()) size = r.transformation() & QImageIOHandler::TransformationRotate90 ? s.transposed() : s;
    }
    const auto z = slide.size();
    const double k = qMin(1.0, qMin(z.width * 0.8 / size.width(), z.height * 0.8 / size.height())), w = rounded(size.width() * k), h = rounded(size.height() * k);
    const QPointF c = at.value_or(QPointF(z.width / 2, z.height / 2));
    auto e = makeShape(name, {rounded(c.x() - w / 2), rounded(c.y() - h / 2), w, h});
    fillWith(e, ProMedia(QUrl::fromLocalFile(*home), *kind, {size.width(), size.height()}));
    setAspectLocked(e, true);
    return e;
}
void SlideEditor::insertFiles(const QStringList &paths, const std::optional<QPointF> &at, bool passing)
{
    QList<ProElement> made;
    for (const auto &p : paths) if (const auto e = objectFor(p, context, now, freeName(QFileInfo(p).completeBaseName()), at, passing)) made.append(*e);
    if (!made.isEmpty()) insert(made, made.size() == 1 ? QStringLiteral("Add media") : QStringLiteral("Add %1 media").arg(made.size()));
    else if (!paths.isEmpty()) emit context->ui()->notice(paths.size() == 1 ? QStringLiteral("“%1” is not a picture or video that can be shown here.").arg(QFileInfo(paths.first()).fileName()) : QStringLiteral("None of these files is a picture or video that can be shown here."), false);
}
QString SlideEditor::freeName(const QString &base) const
{
    QSet<QString> used;
    for (const auto &e : objects) used.insert(e.name());
    if (!used.contains(base)) return base;
    for (int i = 2;; ++i) if (const QString n = QStringLiteral("%1 %2").arg(base).arg(i); !used.contains(n)) return n;
}
void SlideEditor::remove()
{
    QSet<QString> ids, builds;
    for (const auto &e : selected()) if (!e.isLocked()) { ids.insert(e.id()); for (const auto &b : {buildIn(e), buildOut(e)}) if (b) builds.insert(b->id); }
    if (ids.isEmpty()) return;
    apply(ids.size() == 1 ? QStringLiteral("Delete object") : QStringLiteral("Delete objects"), [&](ProSlide &s) {
        auto l = s.elements();
        l.removeIf([&](const ProElement &e) { return ids.contains(e.id()); });
        s.setElements(l);
        if (builds.isEmpty()) return;
        auto order = buildOrder(s);
        if (order.removeIf([&](const QString &b) { return builds.contains(b); })) setBuildOrder(s, order);
    });
    select(picked - ids);
}
void SlideEditor::duplicate(double shift)
{
    QList<ProElement> copies;
    for (const auto &o : selected()) {
        auto e = withNewIdentity(o);
        e.setName(freeName(e.name().isEmpty() ? QStringLiteral("Object") : e.name()));
        auto f = e.frame(); f.x += shift; f.y += shift;
        e.setFrame(f);
        copies.append(e);
    }
    if (!copies.isEmpty()) insert(copies, copies.size() == 1 ? QStringLiteral("Duplicate object") : QStringLiteral("Duplicate objects"));
}
void SlideEditor::selectAll() { QSet<QString> ids; for (const auto &e : objects) if (!e.isLocked() && !e.isHidden()) ids.insert(e.id()); select(ids); }
void SlideEditor::selectNext(int d)
{
    QStringList ids;
    qsizetype at = -1;
    for (const auto &e : objects) if (!e.isHidden()) { if (at < 0 && picked.contains(e.id())) at = ids.size(); ids.append(e.id()); }
    if (ids.isEmpty()) return;
    select({ids[at < 0 ? (d > 0 ? 0 : ids.size() - 1) : (at + d + ids.size()) % ids.size()]});
}

// MARK: Order, alignment
void SlideEditor::arrange(Order o)
{
    if (picked.isEmpty()) return;
    apply(QStringLiteral("Change order"), [&](ProSlide &s) {
        const auto was = s.elements();
        auto l = was;
        const auto in = [&](const ProElement &e) { return picked.contains(e.id()); };
        const auto n = l.size();
        switch (o) {
        case Order::Front: std::stable_partition(l.begin(), l.end(), [&](const ProElement &e) { return !in(e); }); break;
        case Order::Back: std::stable_partition(l.begin(), l.end(), in); break;
        case Order::Forward: for (auto i = n - 2; i >= 0; --i) if (in(l[i]) && !in(l[i + 1])) l.swapItemsAt(i, i + 1); break;
        case Order::Backward: for (qsizetype i = 1; i < n; ++i) if (in(l[i]) && !in(l[i - 1])) l.swapItemsAt(i, i - 1); break;
        }
        if (l != was) s.setElements(l);
    });
}
void SlideEditor::move(const QString &id, const QString &target)
{
    if (id == target) return;
    apply(QStringLiteral("Change order"), [&](ProSlide &s) {
        auto l = s.elements();
        std::reverse(l.begin(), l.end());
        const auto find = [&](const QString &w) { for (qsizetype i = 0; i < l.size(); ++i) if (l[i].id() == w) return i; return qsizetype(-1); };
        const auto i = find(id);
        if (i < 0) return;
        const auto e = l.takeAt(i);
        const auto to = target.isEmpty() ? -1 : find(target);
        l.insert(to < 0 ? l.size() : to, e);
        std::reverse(l.begin(), l.end());
        s.setElements(l);
    });
}
static QList<ProElement> loose(QList<ProElement> l) { l.removeIf([](const ProElement &e) { return e.isLocked(); }); return l; }
void SlideEditor::align(Side side, std::optional<bool> toSlide)
{
    const auto l = loose(selected());
    if (l.isEmpty()) return;
    const QRectF box = toSlide.value_or(l.size() == 1) ? QRectF(QPointF(), now.size().size()) : boundsOf(l);
    applySelected(QStringLiteral("Align"), [&](ProElement &e) {
        const QRectF b = boundsOf(e);
        auto f = e.frame();
        switch (side) {
        case Side::Left: f.x += box.left() - b.left(); break;
        case Side::CenterX: f.x += box.center().x() - b.center().x(); break;
        case Side::Right: f.x += box.right() - b.right(); break;
        case Side::Top: f.y += box.top() - b.top(); break;
        case Side::CenterY: f.y += box.center().y() - b.center().y(); break;
        case Side::Bottom: f.y += box.bottom() - b.bottom(); break;
        }
        place(e, f);
    });
}
void SlideEditor::distribute(bool h)
{
    auto l = loose(selected());
    if (l.size() < 3) return;
    std::stable_sort(l.begin(), l.end(), [h](const ProElement &a, const ProElement &b) { return h ? boundsOf(a).center().x() < boundsOf(b).center().x() : boundsOf(a).center().y() < boundsOf(b).center().y(); });
    const QRectF a = boundsOf(l.first()), z = boundsOf(l.last());
    double total = 0;
    for (const auto &e : l) total += h ? boundsOf(e).width() : boundsOf(e).height();
    const double gap = ((h ? z.right() - a.left() : z.bottom() - a.top()) - total) / double(l.size() - 1);
    double at = h ? a.left() : a.top();
    QHash<QString, double> places;
    for (const auto &e : l) { places.insert(e.id(), at); at += (h ? boundsOf(e).width() : boundsOf(e).height()) + gap; }
    applySelected(QStringLiteral("Distribute"), [&](ProElement &e) {
        if (!places.contains(e.id())) return;
        auto f = e.frame();
        if (h) f.x += places.value(e.id()) - boundsOf(e).left(); else f.y += places.value(e.id()) - boundsOf(e).top();
        place(e, f);
    });
}
void SlideEditor::fillSlide() { const auto z = now.size(); applySelected(QStringLiteral("Fill slide"), [&](ProElement &e) { place(e, {0, 0, z.width, z.height}); }); }

// MARK: Clipboard
bool SlideEditor::copy()
{
    const auto l = selected();
    if (l.isEmpty()) return false;
    QList<WireMessage> raws;
    QStringList words;
    for (const auto &e : l) { raws.append(e.raw); if (const QString t = RichText::plain(e); !t.isEmpty()) words.append(t); }
    WireMessage m;
    m.setMessages(1, raws);
    m.setString(2, shownID);
    auto *d = new QMimeData;
    d->setData(QString::fromLatin1(clip), m.encoded());
    if (!words.isEmpty()) d->setText(words.join(u'\n'));
    board.write(d);
    return true;
}
void SlideEditor::cut() { if (copy()) remove(); }
void SlideEditor::pasteSlides(const QMimeData *from)
{
    const auto *m = from ? from : board.read();
    const auto c = m && host->canAddSlides() ? SlideClip::read(m) : std::nullopt;
    if (!c) return;
    endTyping(); flush();
    const auto made = host->paste(*c, shownID);
    if (!made.isEmpty()) { reload(); show(made.first()); }
}
void SlideEditor::copySlide(const QString &id)
{
    endTyping(); flush();
    if (auto *d = host->document()) if (const auto c = SlideClip::of(QStringList{id}, d->content())) board.write(c->mimeData());
}
bool SlideEditor::canPaste() const
{
    const auto *m = board.read();
    return m && (m->hasFormat(QString::fromLatin1(clip)) || SlideClip::isIn(m) || m->hasUrls() || m->hasImage() || m->hasText());
}
void SlideEditor::paste(const QMimeData *from, const std::optional<QPointF> &at)
{
    const auto *m = from ? from : board.read();
    if (!m || shownID.isEmpty()) return;
    if (const auto d = m->data(QString::fromLatin1(clip)); !d.isEmpty()) {
        const auto w = WireMessage::parse(d);
        if (!w) return;
        const bool same = w->string(2) == shownID;
        QList<ProElement> made;
        for (const auto &raw : w->messages(1)) { auto e = withNewIdentity(ProElement(raw)); if (same) { auto f = e.frame(); f.x += 20; f.y += 20; e.setFrame(f); } made.append(e); }
        if (!made.isEmpty()) insert(made, made.size() == 1 ? QStringLiteral("Paste object") : QStringLiteral("Paste objects"));
        return;
    }
    if (host->canAddSlides() && SlideClip::isIn(m)) { pasteSlides(m); return; }
    QStringList paths;
    for (const auto &u : m->urls()) if (u.isLocalFile()) paths.append(u.toLocalFile());
    if (!paths.isEmpty()) { insertFiles(paths, at); return; }
    if (m->hasImage()) {
        const auto img = qvariant_cast<QImage>(m->imageData());
        const QString file = QDir::tempPath() + QStringLiteral("/Pasted picture %1.png").arg(QDateTime::currentSecsSinceEpoch());
        if (!img.isNull() && img.save(file)) { insertFiles({file}, at, true); QFile::remove(file); }
        return;
    }
    if (const QString t = m->text(); !t.isEmpty()) {
        const auto z = now.size();
        QString words = t;
        words.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
        while (words.endsWith(u'\n')) words.chop(1);
        insert({makeText(words, center(z.width * 0.8, z.height * 0.5), freeName(QStringLiteral("Text")))}, QStringLiteral("Paste text"));
    }
}
void SlideEditor::copyStyle()
{
    const auto l = selected();
    if (l.isEmpty()) return;
    copiedStyle = l.first();
    emit copiedStyleChanged();
}
void SlideEditor::pasteStyle()
{
    if (!copiedStyle) return;
    endTyping();
    applySelected(QStringLiteral("Paste style"), [](ProElement &e) { theming::adoptStyle(e, *copiedStyle, false); });
}

} // namespace amvon::editor
