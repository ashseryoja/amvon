#include "Feature.h"
#include "WindowUndo.h"
#include "Desktop.h"
#include "MediaFiles.h"
#include <QFileInfo>
#include <QJSEngine>
#include <QQmlEngine>
#include <QSettings>
#include <QStandardPaths>

namespace amvon {

void UIRegistry::add(const char *slot, const QString &id, const QString &title, const QString &symbol, const QUrl &view, int order)
{
    const QString s = QString::fromLatin1(slot);
    all.removeIf([&](const Entry &e) { return e.id == id && e.slot == s; });
    all.append({id, s, title, symbol, order, view});
    std::stable_sort(all.begin(), all.end(), [](const Entry &a, const Entry &b) { return a.order != b.order ? a.order < b.order : a.title < b.title; });
    emit entriesChanged();
}
void UIRegistry::addMenu(const QString &menu, const QString &title, const KeyShortcut &key, std::function<void()> action, std::function<bool()> isEnabled)
{
    const QString id = title == u"-" ? menu + QStringLiteral("/-%1").arg(items.size()) : menu + u'/' + title;
    items.append({id, menu, title, key, std::move(action), std::move(isEnabled)});
    emit menusChanged();
}
void UIRegistry::addMenu(const QString &menu, const QString &title, const KeyShortcut &key, std::function<void()> action, std::function<bool()> isEnabled, std::function<QString()> titleNow)
{
    addMenu(menu, title, key, std::move(action), std::move(isEnabled));
    items.last().titleNow = std::move(titleNow);
}
void UIRegistry::keepTool()
{
    static const QString place = QStringLiteral("Layout/tool");
    if (t.isEmpty()) setTool(QSettings().value(place).toString());
    connect(this, &UIRegistry::toolChanged, this, [this] { QSettings().setValue(place, t); });
}
void UIRegistry::setMenu(const QString &menu, const QString &owner, const QList<Item> &list)
{
    const QString prefix = owner + u'>' + menu + u'/';
    items.removeIf([&](const MenuItem &i) { return i.id.startsWith(prefix); });
    int n = 0;
    for (const auto &i : list) items.append({prefix + QString::number(n++), menu, i.title, i.key, i.action, i.isEnabled});
    emit menusChanged();
}
QString UIRegistry::use(const KeyShortcut &s, const QString &owner) const
{
    for (const auto &i : items) if ((owner.isEmpty() || !i.id.startsWith(owner + u'>')) && i.key.matches(s)) return i.title;
    return {};
}
bool UIRegistry::trigger(const KeyShortcut &s, bool typing)
{
    if (KeyShortcut::isRecording || (typing && !s.worksWhileTyping())) return false;
    if (keysFirst && keysFirst(s, typing)) return true;
    static const KeyShortcut back("Ctrl+Z"), again("Ctrl+Y"), alsoAgain("Ctrl+Shift+Z");
    if (const bool isBack = back.matches(s); !typing && (isBack || again.matches(s) || alsoAgain.matches(s)))
        if (auto *own = WindowUndo::inFront()) { if (isBack) own->undo(); else own->redo(); return true; }
    for (const auto &i : std::as_const(items))
        if (i.action && i.key.matches(s) && (!i.isEnabled || i.isEnabled())) { const auto run = i.action; run(); return true; }
    return false;
}
QVariantList UIRegistry::entries(const QString &slot) const
{
    QVariantList r;
    for (const auto &e : all) if (e.slot == slot) r.append(QVariantMap{{"id", e.id}, {"slot", e.slot}, {"title", e.title}, {"symbol", e.symbol}, {"order", e.order}, {"view", e.view}});
    return r;
}
QVariantList UIRegistry::menus() const
{
    static const QStringList order{"File", "Edit", "View", "Presentation", "Media", "DJ", "Screens", "Window", "Help"};
    QStringList names = order;
    for (const auto &i : items) if (!names.contains(i.menu)) names.insert(names.size() - 2, i.menu);
    QVariantList r;
    for (const auto &n : std::as_const(names)) {
        QVariantList l;
        for (const auto &i : items) if (i.menu == n) l.append(QVariantMap{{"id", i.id}, {"title", i.titleNow ? i.titleNow() : i.title}, {"key", i.key.title()}, {"windowsKey", i.key.windowsTitle()}, {"enabled", !i.isEnabled || i.isEnabled()}});
        if (!l.isEmpty()) r.append(QVariantMap{{"menu", n}, {"items", l}});
    }
    return r;
}
void UIRegistry::activate(const QString &id)
{
    for (const auto &i : std::as_const(items)) if (i.id == id) { const auto run = i.action; if (run && (!i.isEnabled || i.isEnabled())) run(); return; }
}

static AppContext *theContext = nullptr;
AppContext::AppContext(Workspace *workspace, QObject *parent) : QObject(parent), ws(workspace)
{
    docs = new DocumentStore(ws, this);
    state = new LiveState(this);
    center = new CommandCenter(this);
    registry = new UIRegistry(this);
    hub = new UndoHub(this);
    auto *notices = registry->notices();
    ws->onTrouble([notices = QPointer(notices)](const QString &text, const QString &file) {
        if (notices) notices->post(text, true, file.isEmpty() ? QString() : desktop::revealTitle(), [file] { desktop::reveal({file}); });
    });
    connect(docs, &DocumentStore::failed, this, [this](PresentationDocument *d, const QString &why) {
        // The page with the slides says it itself about the one that is open there.
        const bool isOpen = docs->current() == d;
        registry->notices()->post(QStringLiteral("“%1” is not saved. %2").arg(d->name(), why), true, isOpen ? QString() : QStringLiteral("Open it"), [this, d = QPointer(d)] { if (d) { docs->setCurrent(d); registry->setMode(QStringLiteral("show")); } });
    });
    if (!ws->looks.items().isEmpty()) state->setLook(ws->looks.items().first().id);
    connect(&ws->looks, &StoreBase::replaced, this, [this] { if (!ws->looks.find(state->look()) && !ws->looks.items().isEmpty()) state->setLook(ws->looks.items().first().id); });
    theContext = this;
}
AppContext::~AppContext() { if (theContext == this) theContext = nullptr; }
AppContext *AppContext::instance() { return theContext; }
AppContext *AppContext::create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(theContext, QJSEngine::CppOwnership); return theContext; }
QList<PresentationDocument *> AppContext::saveAll()
{
    emit willSave();
    const auto lost = docs->saveAll();
    ws->flush();
    return lost;
}
void AppContext::postUndoable(const QString &text, UndoHub *by)
{
    if (!by) by = hub;
    auto *notices = registry->notices();
    const int id = notices->post(text, false, QStringLiteral("Undo"), [by = QPointer(by)] { if (by) by->undoLists(); });
    connect(by, &UndoHub::changed, notices, [notices, id] { notices->dismiss(id); }, Qt::SingleShotConnection);
}
std::optional<QString> AppContext::take(const QString &file, bool passing)
{
    QString error;
    const auto home = ws->home(file, passing, &error);
    if (!home) registry->notices()->post(QStringLiteral("“%1” could not be added. %2").arg(QFileInfo(file).fileName(), error));
    return home;
}
void AppContext::choose(const QVariantMap &wish, const QJSValue &then) const
{
    mediafiles::Kinds kinds;
    for (const auto &n : wish["kinds"].toStringList()) if (const auto k = json::named<MediaItem::Kind>(n)) kinds.append(*k);
    desktop::choose(mediafiles::choice(wish["title"].toString(), wish["button"].toString(), kinds, wish["many"].toBool()), [then](const QStringList &paths) {
        QList<QUrl> urls;
        for (const auto &p : paths) urls.append(QUrl::fromLocalFile(p));
        const QJSValue r = then.call({qjsEngine(instance())->toScriptValue(urls)});
        if (r.isError()) qWarning().noquote() << r.toString();
    });
}
LookSpec AppContext::look() const
{
    if (const auto &e = state->editedLook(); e && e->id == state->look()) return *e;
    if (const auto *l = ws->looks.find(state->look())) return *l;
    if (!ws->looks.items().isEmpty()) return ws->looks.items().first();
    LookSpec l;
    l.name = QStringLiteral("Default");
    return l;
}
std::optional<QString> AppContext::resolve(const QUrl &u) const
{
    if (u.isEmpty()) return std::nullopt;
    if (!u.isLocalFile()) return u.toString();
    const QString path = u.toLocalFile();
    if (QFileInfo::exists(path)) return files::standard(path);
    const QString local = ws->mediaPath() + u'/' + QFileInfo(path).fileName();
    return QFileInfo(local).isFile() ? std::optional(local) : std::nullopt;
}
QString AppContext::folder(int relativeRoot)
{
    using S = QStandardPaths;
    static const QHash<int, S::StandardLocation> places{{2, S::HomeLocation}, {3, S::DocumentsLocation}, {4, S::DownloadLocation}, {5, S::MusicLocation}, {6, S::PicturesLocation}, {7, S::MoviesLocation}, {11, S::DesktopLocation}};
    const auto p = places.constFind(relativeRoot);
    return p == places.constEnd() ? QString() : S::writableLocation(*p);
}
std::optional<QString> AppContext::resolve(const ProMedia &m) const
{
    const auto u = m.url();
    if (u && (!u->isLocalFile() || QFileInfo::exists(u->toLocalFile()))) return resolve(*u);
    // A file from another computer or user: the same place below this user's own folders.
    if (const auto r = m.relativePath()) {
        if (const QString place = folder(m.relativeRoot()); !place.isEmpty()) { const QString f = place + u'/' + *r; if (QFileInfo(f).isFile()) return files::standard(f); }
    }
    return u ? resolve(*u) : std::nullopt;
}
QHash<QUrl, QString> AppContext::files(const QList<ProElement> &elements) const
{
    QHash<QUrl, QString> r;
    for (const auto &e : elements) if (const auto m = e.fillMedia()) if (const auto u = m->url(); u && !r.contains(*u)) if (const auto f = resolve(*m)) r.insert(*u, *f);
    return r;
}
std::optional<MediaItem> AppContext::mediaItem(const ProMedia &m) const
{
    const auto p = resolve(m);
    if (!p) return std::nullopt;
    MediaItem item(QFileInfo(*p).completeBaseName(), *p, m.content() == ProMedia::Content::Audio ? MediaItem::Kind::Audio : m.content() == ProMedia::Content::Video ? MediaItem::Kind::Video : MediaItem::Kind::Image);
    item.inPoint = mediafiles::start(m);
    return item;
}

} // namespace amvon
