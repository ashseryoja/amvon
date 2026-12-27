#include "Pages.h"
#include "Commands.h"
#include "Inspector.h"
#include <QClipboard>
#include <QGuiApplication>
#include <algorithm>

namespace amvon::editor {

// MARK: The presentation in the editor
EditorKeeper::EditorKeeper(QObject *parent) : QObject(parent), context(AppContext::instance())
{
    if (!context) return;
    connect(context->documents(), &DocumentStore::currentChanged, this, &EditorKeeper::follow);
    follow();
}
EditorKeeper::~EditorKeeper()
{
    leave();
    delete e;
}
void EditorKeeper::leave()
{
    if (!e) return;
    e->endTyping(); e->flush();
    auto *docs = context->documents();
    if (e->hasSlide() && e->host->document() == docs->current() && !docs->selectedCues().contains(e->slideID())) docs->setSelectedCues({e->slideID()});
}
void EditorKeeper::follow()
{
    auto *d = context->documents()->current();
    if (e ? e->host->document() == d && d : !d) return;
    auto *old = e;
    if (old) { old->endTyping(); old->flush(); }
    e = nullptr;
    if (d) {
        QString first;
        for (const auto &s : d->content().sequence()) if (context->documents()->selectedCues().contains(s.cue.id())) { first = s.cue.id(); break; }
        e = new SlideEditor(context, new DocumentHost(d), first, this);
    }
    emit editorChanged();
    if (old) old->deleteLater();
}

// MARK: Slides
SlideList::SlideList(QObject *parent) : QObject(parent), list(new RowList({"number", "name", "section", "color", "slide", "ratio", "isOn", "isTight", "isShown"}, this)) {}
void SlideList::setEditor(SlideEditor *v)
{
    if (v == e) return;
    if (e) e->disconnect(this);
    e = v;
    known.clear();
    if (e) { connect(e, &SlideEditor::slidesChanged, this, &SlideList::refresh); connect(e, &SlideEditor::slideChanged, this, &SlideList::refresh); }
    emit editorChanged();
    refresh();
}
void SlideList::refresh()
{
    QList<RowList::Row> rows;
    if (e) {
        const auto &all = e->slides();
        QHash<QString, Tight> now;
        for (qsizetype i = 0; i < all.size(); ++i) {
            const auto &s = all[i];
            const bool isShown = s.id == e->slideID(), starts = !s.section.isEmpty() && (i == 0 || all[i - 1].sectionID != s.sectionID);
            const ProSlide &slide = isShown ? e->slide() : s.slide;
            auto t = known.value(s.id);
            if (!known.contains(s.id) || !(t.slide == slide)) {
                const auto objects = slide.elements();
                t = {slide, std::any_of(objects.cbegin(), objects.cend(), [](const ProElement &x) { return !x.isHidden() && TextLayout::overflows(x); })};
            }
            now.insert(s.id, t);
            rows.append({s.id, {int(i + 1), s.name, starts ? s.section : QString(), starts && s.color ? QVariant::fromValue(s.color->color()) : QVariant::fromValue(QColor(Qt::transparent)), QVariant::fromValue(slide), slide.size().width > 0 ? slide.size().height / slide.size().width : 0.5625, s.isEnabled, t.isTight, isShown}});
        }
        known = now;
    }
    list->setRows(rows);
    if (const int c = current(); c != shown) { shown = c; emit currentChanged(); }
}
bool SlideList::canPaste() const { return e && SlideClip::isIn(e->board.read()); }
void SlideList::add(const QString &after, bool copying) { if (!e) return; if (!after.isEmpty()) e->show(after); e->addSlide(copying); }
void SlideList::copy(const QString &id) { if (e) e->copySlide(id); }
void SlideList::paste(const QString &after) { if (!e) return; e->show(after); e->pasteSlides(); }
void SlideList::remove(const QString &id) { if (!e) return; e->show(id); e->deleteSlide(); }

// MARK: Objects
ObjectList::ObjectList(QObject *parent) : QObject(parent), list(new RowList({"title", "symbol", "isHidden", "isLocked", "isOutside", "isSelected"}, this)) {}
void ObjectList::setEditor(SlideEditor *v)
{
    if (v == e) return;
    if (e) e->disconnect(this);
    e = v;
    if (e) { connect(e, &SlideEditor::slideChanged, this, &ObjectList::refresh); connect(e, &SlideEditor::selectionChanged, this, &ObjectList::refresh); }
    emit editorChanged();
    refresh();
}
void ObjectList::refresh()
{
    QList<RowList::Row> rows;
    if (e) {
        const auto z = e->slide().size();
        const auto &all = e->elements();
        for (auto o = all.crbegin(); o != all.crend(); ++o) rows.append({o->id(), {titleOf(*o), symbolOf(*o), o->isHidden(), o->isLocked(), !boundsOf(*o).intersects(QRectF(0, 0, z.width, z.height)), e->selection().contains(o->id())}});
    }
    list->setRows(rows);
}
void ObjectList::click(const QString &id)
{
    if (!e) return;
    e->endTyping();
    if (!(QGuiApplication::keyboardModifiers() & (Qt::ControlModifier | Qt::ShiftModifier))) { e->select({id}); return; }
    auto s = e->selection();
    if (!s.remove(id)) s.insert(id);
    e->select(s);
}
void ObjectList::toggleLock(const QString &id)
{
    const auto *o = e ? e->element(id) : nullptr;
    if (!o) return;
    const bool on = !o->isLocked();
    e->apply(on ? QStringLiteral("Lock") : QStringLiteral("Unlock"), [&](ProSlide &s) { editElement(s, id, [&](ProElement &x) { x.setLocked(on); }); });
    e->commit();
}
void ObjectList::toggleHidden(const QString &id)
{
    const auto *o = e ? e->element(id) : nullptr;
    if (!o) return;
    const bool on = !o->isHidden();
    e->apply(on ? QStringLiteral("Hide") : QStringLiteral("Show"), [&](ProSlide &s) { editElement(s, id, [&](ProElement &x) { x.setHidden(on); }); });
    e->commit();
}
void ObjectList::move(const QString &id, const QString &before) { if (e && id != before) { e->move(id, before); e->commit(); } }
QVariantList ObjectList::menu(const QString &id)
{
    if (!e) return {};
    e->endTyping();
    if (!e->selection().contains(id)) e->select({id});
    QVariantList m;
    const auto line = QVariantMap{{QStringLiteral("line"), true}};
    const auto &a = commands::arrange();
    for (qsizetype i = 0; i < 8; ++i) { if (i == 2 || i == 6) m.append(line); m.append(commands::entry(a[i], e)); }
    m.append(line);
    for (const auto &c : commands::style()) m.append(commands::entry(c, e));
    return m;
}
void ObjectList::choose(const QString &command) { commands::choose(command, e); }

// MARK: Tools
void CanvasTools::setEditor(SlideEditor *v)
{
    if (v == e) return;
    if (e) e->disconnect(this);
    e = v;
    if (e) { connect(e, &SlideEditor::slideChanged, this, &CanvasTools::changed); connect(e, &SlideEditor::slidesChanged, this, &CanvasTools::changed); }
    emit editorChanged();
    emit changed();
}
bool CanvasTools::hasOthers() const { const auto *d = e ? e->host->document() : nullptr; return d && d->content().cues.size() > 1; }
QStringList CanvasTools::filters()
{
    const auto stars = [](const QStringList &l) { QStringList o; for (const auto &x : l) o.append(QStringLiteral("*.") + x); return o.join(u' '); };
    return {QStringLiteral("Pictures and videos (%1)").arg(stars(pictureEndings() + videoEndings())), QStringLiteral("Pictures (%1)").arg(stars(pictureEndings())), QStringLiteral("Videos (%1)").arg(stars(videoEndings()))};
}
QVariantList CanvasTools::shapes() const
{
    const auto item = [](const QString &title, const QString &symbol) { return QVariantMap{{QStringLiteral("id"), title}, {QStringLiteral("title"), title}, {QStringLiteral("symbol"), symbol}, {QStringLiteral("enabled"), true}}; };
    QVariantList l;
    for (const auto &s : readyShapes()) l.append(item(s.title, s.symbol));
    l.append(QVariantMap{{QStringLiteral("line"), true}});
    l.append(item(QStringLiteral("Line"), QStringLiteral("line.diagonal")));
    return l;
}
void CanvasTools::addShape(const QString &title)
{
    if (!e) return;
    if (title == u"Line") e->insertLine();
    else for (const auto &s : readyShapes()) if (s.title == title) { e->insertShape(s.shape, s.title); break; }
    e->commit();
}
void CanvasTools::addFiles(const QList<QUrl> &files)
{
    QStringList paths;
    for (const auto &u : files) if (u.isLocalFile()) paths.append(u.toLocalFile());
    if (e && !paths.isEmpty()) { e->insertFiles(paths); e->commit(); }
}
void CanvasTools::addGuides()
{
    if (!e) return;
    const auto z = e->slide().size();
    e->apply(QStringLiteral("Add guides"), [&](ProSlide &s) { ProGuide a, b; a.isVertical = true; a.position = z.width / 2; b.position = z.height / 2; setGuides(s, guides(s) + QList<ProGuide>{a, b}); });
    e->commit();
}
void CanvasTools::removeGuides() { if (e) { e->apply(QStringLiteral("Remove guides"), [](ProSlide &s) { setGuides(s, {}); }); e->commit(); } }
void CanvasTools::useGuidesEverywhere()
{
    if (!hasOthers()) return;
    e->flush();
    const auto g = guides(e->slide());
    e->host->document()->edit(QStringLiteral("Guides on all slides"), [&](ProPresentation &p) { slidetools::eachSlide(p, [&](ProSlide &s) { setGuides(s, g); }); });
}

} // namespace amvon::editor
