#include "Themes.h"
#include "Render/EmptySlide.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <algorithm>

namespace amvon::editor {

// MARK: Files
ThemeStore::ThemeStore(Workspace *w, QObject *parent) : QObject(parent), workspace(w), discard([](const QString &p) { return QFile::moveToTrash(p); }), list(w->themeNames()) {}
void ThemeStore::reload() { list = workspace->themeNames(); emit changed(); }
bool ThemeStore::done(bool ok, const QString &why) { problem = ok ? QString() : why; reload(); return ok; }
QString ThemeStore::clean(const QString &wanted)
{
    QStringList parts;
    for (const auto &p : wanted.split(u'/')) if (const QString n = p.trimmed(); !n.isEmpty() && !n.startsWith(u'.')) parts.append(files::safeName(n));
    return parts.isEmpty() ? QStringLiteral("Theme") : parts.join(u'/');
}
QString ThemeStore::free(const QString &wanted) const
{
    const QString base = clean(wanted);
    if (!QFileInfo::exists(folder(base))) return base;
    for (int n = 2;; ++n) if (const QString x = base + u' ' + QString::number(n); !QFileInfo::exists(folder(x))) return x;
}
QString ThemeStore::create(const QString &wanted, const std::optional<ProTheme> &theme)
{
    const QString n = free(wanted);
    QString why;
    return done(files::write(file(n), (theme ? *theme : themes::starter()).encoded(), &why), why) ? n : QString();
}
static bool copyFolder(const QString &from, const QString &to)
{
    if (!QDir().mkpath(to)) return false;
    for (const auto &i : QDir(from).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden)) {
        const QString there = to + u'/' + i.fileName();
        if (i.isDir() ? !copyFolder(i.absoluteFilePath(), there) : !QFile::copy(i.absoluteFilePath(), there)) return false;
    }
    return true;
}
QString ThemeStore::duplicate(const QString &n)
{
    const QString to = free(n + QStringLiteral(" copy"));
    if (!done(copyFolder(folder(n), folder(to)), QStringLiteral("“%1” could not be copied.").arg(n))) return {};
    // The copy's slides are its own, so Looks can tell them apart.
    if (auto t = workspace->theme(to)) {
        for (auto &s : t->slides) s.setSlide(withNewIdentity(s.slide()));
        QString why;
        done(files::write(file(to), t->encoded(), &why), why);
    }
    return to;
}
QString ThemeStore::rename(const QString &n, const QString &wanted)
{
    if (wanted == n || wanted.trimmed().isEmpty()) return n;
    const QString why = QStringLiteral("“%1” could not be renamed.").arg(n);
    // Only capitals changed: the disk takes both names for the same folder, so go through a third one.
    if (wanted.compare(n, Qt::CaseInsensitive) == 0) {
        const QString between = folder(n + u' ' + QUuid::createUuid().toString(QUuid::WithoutBraces));
        const bool first = QDir().rename(folder(n), between), ok = first && QDir().rename(between, folder(wanted));
        if (first && !ok) QDir().rename(between, folder(n));
        if (!done(ok, why)) return {};
        follow(n, wanted);
        return wanted;
    }
    const QString to = free(wanted);
    QDir().mkpath(QFileInfo(folder(to)).path());
    if (!done(QDir().rename(folder(n), folder(to)), why)) return {};
    follow(n, to);
    return to;
}
void ThemeStore::follow(const QString &n, const QString &to)
{
    workspace->looks.edit([&](QList<LookSpec> &l) { for (auto &look : l) for (auto s = look.screens.begin(); s != look.screens.end(); ++s) if (s->theme && s->theme->theme == n) s->theme->theme = to; });
}
void ThemeStore::remove(const QString &n) { done(discard(folder(n)), QStringLiteral("“%1” could not be moved to the Recycle Bin.").arg(n)); }
QStringList ThemeStore::uses(const QString &n) const
{
    QStringList out;
    for (const auto &l : workspace->looks.items()) if (std::any_of(l.screens.cbegin(), l.screens.cend(), [&](const LookSpec::Screen &s) { return s.theme && s.theme->theme == n; })) out.append(QStringLiteral("Look “%1”").arg(l.name));
    return out;
}

namespace themes {
ProTheme starter()
{
    const ProSize size(1920, 1080);
    const auto words = [](const QString &text, const QString &name, const ProRect &f, double z) { auto e = makeText(text, f, name, z); e.raw.setInt(4, 3); e.setTextScaling(ProElement::Scaling::FontDown); return e; };
    const auto slide = [&](const QString &name, const QList<ProElement> &l) { ProSlide s(size); s.setDrawsBackground(true); s.setBackground(ProColor::black()); s.setElements(l); ProTheme::Slide r; r.setSlide(s); r.setName(name); return r; };
    const QString here = QStringLiteral("Your words here"), main = QStringLiteral("Main");
    ProTheme t;
    t.slides = {slide(QStringLiteral("Words"), {words(here, main, {120, 140, 1680, 800}, 96)}),
                slide(QStringLiteral("Two languages"), {words(here, main, {120, 140, 1680, 500}, 96), words(QStringLiteral("Second language"), QStringLiteral("Translation"), {120, 690, 1680, 250}, 56)})};
    return t;
}
void apply(const ProSlide &theme, PresentationDocument *doc, const std::optional<QSet<QString>> &cues)
{
    if (!doc) return;
    doc->edit(QStringLiteral("Apply theme"), [&](ProPresentation &p) { for (auto &c : p.cues) if (!cues || cues->contains(c.id())) if (const auto s = c.slide()) c.setSlide(slidetools::apply(theme, *s)); });
}
}

// MARK: One theme
ThemeHost::ThemeHost(const QString &name, const QString &path, const QString &backups, const QByteArray &data, const ProTheme &theme, QObject *parent) : EditorHost(parent), title(name), path(path), backups(backups), disk(data), content(theme)
{
    pending.setSingleShot(true);
    pending.setInterval(600);
    connect(&pending, &QTimer::timeout, this, &ThemeHost::save);
}
ThemeHost *ThemeHost::open(const QString &name, const ThemeStore &store, QObject *parent)
{
    const auto d = files::read(store.file(name));
    const auto t = d ? ProTheme::parse(*d) : std::nullopt;
    return t ? new ThemeHost(name, store.file(name), store.workspace->backupsPath(), *d, *t, parent) : nullptr;
}
int ThemeHost::indexOf(const QString &id) const { for (int i = 0; i < content.slides.size(); ++i) if (content.slides[i].id() == id) return i; return -1; }
QList<HostSlide> ThemeHost::slides() const
{
    QList<HostSlide> out;
    for (const auto &s : content.slides) out.append({s.id(), s.name(), s.slide(), {}, {}, std::nullopt, true});
    return out;
}
std::optional<ProSlide> ThemeHost::slide(const QString &id) const { const int i = indexOf(id); return i < 0 ? std::nullopt : std::optional(content.slides[i].slide()); }
void ThemeHost::edit(const QString &action, const std::function<void(ProTheme &)> &change)
{
    ProTheme t = content;
    change(t);
    if (t == content) return;
    history.add(action, content);
    take(t);
}
void ThemeHost::take(const ProTheme &t) { content = t; pending.start(); emit changed(); }
void ThemeHost::save()
{
    pending.stop();
    const QByteArray d = content.encoded();
    if (d == disk) return;
    const auto write = [&]() -> QString {
        if (const auto now = files::read(path); now && *now != disk) return QStringLiteral("“%1” was changed by another program. Close this window and open it again.").arg(title);
        QString why;
        if (!hasBackup) {
            const QString copy = QStringLiteral("Theme %1 %2").arg(QString(title).replace(u'/', u'-')).arg(QDateTime::currentSecsSinceEpoch());
            if (!files::write(backups + u'/' + files::safeName(copy), disk, &why)) return why;
            hasBackup = true;
        }
        if (!files::write(path, d, &why)) return why;
        disk = d;
        return {};
    };
    if (const QString now = write(); now != problem) { problem = now; emit errorChanged(); }
}
void ThemeHost::replace(const QString &id, const ProSlide &wanted, const QString &action)
{
    // Objects of a theme are marked as such, so applying another theme later replaces them.
    ProSlide s = wanted;
    const auto was = s.elements();
    auto l = was;
    for (auto &e : l) { const auto now = e.raw.integer(4).value_or(0); if (!(now & 1)) e.raw.setInt(4, now | 1); }
    if (l != was) s.setElements(l);
    edit(action, [&](ProTheme &t) { if (const int i = indexOf(id); i >= 0) t.slides[i].setSlide(s); });
}
QString ThemeHost::insert(const std::optional<ProSlide> &s, const QString &after, const QString &action)
{
    const int at = after.isEmpty() ? -1 : indexOf(after);
    ProTheme::Slide n;
    n.setSlide(s ? withNewIdentity(*s) : ProSlide(content.slides.isEmpty() ? ProSize(1920, 1080) : content.slides.first().slide().size()));
    n.setName(at < 0 ? QStringLiteral("Slide") : content.slides[at].name() + QStringLiteral(" copy"));
    edit(action, [&](ProTheme &t) { t.slides.insert(at < 0 ? t.slides.size() : at + 1, n); });
    return n.id();
}
void ThemeHost::remove(const QStringList &ids) { edit(QStringLiteral("Delete slide"), [&](ProTheme &t) { t.slides.removeIf([&](const ProTheme::Slide &s) { return ids.contains(s.id()); }); }); }
void ThemeHost::rename(const QString &id, const QString &name) { edit(QStringLiteral("Rename slide"), [&](ProTheme &t) { if (const int i = indexOf(id); i >= 0) t.slides[i].setName(name); }); }
void ThemeHost::move(const QString &id, int by) { edit(QStringLiteral("Move slide"), [&](ProTheme &t) { if (const int i = indexOf(id), to = i + by; i >= 0 && to >= 0 && to < t.slides.size()) t.slides.swapItemsAt(i, to); }); }

// MARK: To choose from
void ThemeShelf::reload()
{
    const auto *w = AppContext::instance() ? AppContext::instance()->workspace() : nullptr;
    QVariantList out;
    if (w) for (const auto &n : w->themeNames()) if (const auto t = w->theme(n)) {
        QVariantList slides;
        for (const auto &x : t->slides) {
            const auto s = x.slide();
            const auto z = s.size();
            slides.append(QVariantMap{{QStringLiteral("name"), x.name().isEmpty() ? QStringLiteral("Untitled") : x.name()}, {QStringLiteral("slide"), QVariant::fromValue(s)}, {QStringLiteral("ratio"), z.width > 0 ? z.height / z.width : 0.5625}});
        }
        out.append(QVariantMap{{QStringLiteral("name"), n}, {QStringLiteral("slides"), slides}});
    }
    if (out == list) return;
    list = out;
    emit changed();
}

// MARK: The window
ThemeDesk::ThemeDesk(AppContext *c, QObject *parent) : QObject(parent), context(c), store(new ThemeStore(c->workspace(), this))
{
    connect(store, &ThemeStore::changed, this, &ThemeDesk::namesChanged);
    connect(store, &ThemeStore::changed, this, &ThemeDesk::problemChanged);
    connect(c->documents(), &DocumentStore::currentChanged, this, &ThemeDesk::targetChanged);
    connect(c->documents(), &DocumentStore::selectedCuesChanged, this, &ThemeDesk::targetChanged);
    if (!store->names().isEmpty()) show(store->names().first());
}
ThemeDesk::~ThemeDesk() { save(); delete e; }
void ThemeDesk::save() { if (e) { e->endTyping(); e->flush(); } if (host) host->save(); }
void ThemeDesk::show(const QString &name)
{
    save();
    auto *old = e;
    e = nullptr;
    host = name.isEmpty() ? nullptr : ThemeHost::open(name, *store);
    if (host) { e = new SlideEditor(context, host, {}, this); connect(host, &ThemeHost::errorChanged, this, &ThemeDesk::problemChanged); }
    emit currentChanged();
    emit problemChanged();
    if (old) old->deleteLater();
}
void ThemeDesk::open(const QString &name) { if (name != current() || !host) show(name); }
void ThemeDesk::create() { if (const QString n = store->create(QStringLiteral("New theme")); !n.isEmpty()) show(n); }
void ThemeDesk::duplicate(const QString &name) { save(); if (const QString n = store->duplicate(name); !n.isEmpty()) show(n); }
void ThemeDesk::rename(const QString &name, const QString &wanted)
{
    const bool isOpen = current() == name;
    if (isOpen) save();
    if (const QString n = store->rename(name, wanted); !n.isEmpty() && isOpen && n != name) show(n);
}
void ThemeDesk::remove(const QString &name)
{
    const bool isOpen = current() == name;
    if (isOpen) { save(); auto *old = e; e = nullptr; host = nullptr; emit currentChanged(); delete old; }
    store->remove(name);
    if (isOpen) show(store->names().isEmpty() ? QString() : store->names().first());
}
QString ThemeDesk::warning(const QString &name) const
{
    const auto u = store->uses(name);
    return u.isEmpty() ? QStringLiteral("It goes to the Recycle Bin.") : QStringLiteral("Still used by %1. They will show slides in their own style.").arg(u.join(QStringLiteral(", ")));
}
void ThemeDesk::reveal(const QString &name) const
{
#ifdef Q_OS_WIN
    QProcess::startDetached(QStringLiteral("explorer.exe"), {QStringLiteral("/select,"), QDir::toNativeSeparators(store->file(name))});
#else
    QProcess::startDetached(QStringLiteral("/usr/bin/open"), {QStringLiteral("-R"), store->file(name)});
#endif
}
QString ThemeDesk::presentation() const { const auto *d = context->documents()->current(); return d ? d->name() : QString(); }
int ThemeDesk::chosen() const { return int(context->documents()->selectedCues().size()); }
void ThemeDesk::apply(bool onlyChosen)
{
    auto *d = context->documents()->current();
    if (!d || !e) return;
    e->endTyping(); e->flush();
    themes::apply(e->slide(), d, onlyChosen ? std::optional(context->documents()->selectedCues()) : std::nullopt);
}

} // namespace amvon::editor
