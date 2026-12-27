#include "Import.h"
#include "Core/Documents.h"
#include "Interchange/Files/Documents.h"
#include "Interchange/Media/MediaLink.h"
#include "Interchange/Report.h"
#include <QCollator>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <algorithm>

using namespace Qt::StringLiterals;

namespace amvon::propresenter {

using Level = Report::Level;

QString title(Category c)
{
    static const QString names[] = {u"Libraries"_s, u"Themes"_s, u"Playlists"_s, u"Media and audio playlists"_s, u"Macros"_s, u"Props"_s, u"Timers"_s, u"Group names and colours"_s, u"Slide labels"_s, u"Clear actions in slides"_s, u"Screens"_s, u"Looks and masks"_s, u"Stage layouts"_s};
    return names[int(c)];
}
QString symbol(Category c)
{
    static const QString names[] = {u"books.vertical"_s, u"paintpalette"_s, u"list.bullet.rectangle"_s, u"photo.stack"_s, u"square.stack.3d.up"_s, u"seal"_s, u"timer"_s, u"tag"_s, u"bookmark"_s, u"xmark.circle"_s, u"display.2"_s, u"eye"_s, u"person.wave.2"_s};
    return names[int(c)];
}

// MARK: The folder

static void naturally(QStringList &l)
{
    QCollator c;
    c.setNumericMode(true);
    c.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(l.begin(), l.end(), [&](const QString &a, const QString &b) { return c.compare(a, b) < 0; });
}
static QStringList names(const QString &folder, QDir::Filters what)
{
    QStringList l;
    for (const auto &f : QDir(folder).entryInfoList(what | QDir::NoDotAndDotDot)) if (!f.fileName().startsWith(u'.') && !f.isHidden()) l.append(f.fileName());
    naturally(l);
    return l;
}
QString Source::name() const
{
    const QString own = QFileInfo(root).fileName();
    return own == u"ProPresenter" ? QFileInfo(QFileInfo(root).path()).fileName() + u'/' + own : own;
}
bool Source::looksLikeWorkspace(const QString &folder) { return QFileInfo(folder + u"/Libraries"_s).isDir() && QFileInfo(folder + u"/Configuration"_s).isDir(); }
QList<Source> Source::discover(const QStringList &places)
{
    QList<Source> out;
    auto take = [&](const QString &p) { if (const Source s(p); looksLikeWorkspace(p) && !out.contains(s)) out.append(s); };
    for (const auto &p : places) {
        for (const auto &n : names(p + u"/UserWorkspaces"_s, QDir::Dirs)) take(p + u"/UserWorkspaces/"_s + n);
        take(p);
    }
    return out;
}
QList<Source> Source::discover()
{
#ifdef Q_OS_WIN
    QStringList places;
    if (const QString p = qEnvironmentVariable("APPDATA"); !p.isEmpty()) places.append(QDir::fromNativeSeparators(p) + u"/RenewedVision/ProPresenter"_s);
    for (const auto &p : QStandardPaths::standardLocations(QStandardPaths::DocumentsLocation)) places.append(p + u"/ProPresenter"_s);
    places.append(QDir::homePath() + u"/Documents/ProPresenter"_s);
    return discover(places);
#else
    return {}; // this program is for Windows; on the Mac the other one looks for them
#endif
}
std::optional<Source> Source::inside(const QString &folder)
{
    if (looksLikeWorkspace(folder)) return Source(folder);
    QStringList places{folder};
    for (const auto &n : names(folder, QDir::Dirs)) places.append(folder + u'/' + n);
    const auto l = discover(places);
    return l.size() == 1 ? std::optional(l.first()) : std::nullopt;
}
bool Source::contains(const QString &folder)
{
    const auto real = [](const QString &p) { const QString c = QFileInfo(p).canonicalFilePath(); return medialink::key(c.isEmpty() ? files::standard(p) : c) + u'/'; };
    const QString p = real(folder);
    if (p.contains(u"/renewedvision/")) return true;
    for (const auto &s : discover()) if (p.startsWith(real(s.root))) return true;
    return false;
}
std::optional<QByteArray> Source::settings(const QString &path) const { auto d = files::read(file(path)); return d && !d->isEmpty() ? d : std::nullopt; }
QStringList Source::themeFolders() const
{
    QStringList l;
    const QDir folder(file(u"Themes"_s));
    filesBelow(folder.path(), [&](const QFileInfo &f) { if (f.fileName() == u"Theme" && f.path() != folder.path()) l.append(folder.relativeFilePath(f.path())); return true; });
    naturally(l);
    return l;
}
Inventory Source::inventory(const StopSign &sign, const ProgressReport &progress) const
{
    Inventory out;
    for (const auto &n : names(file(u"Libraries"_s), QDir::Dirs)) {
        const QString folder = file(u"Libraries/"_s + n);
        Inventory::Library l{n, {}, {}};
        for (const auto &f : names(folder, QDir::Files | QDir::Dirs)) if (f.endsWith(u".pro", Qt::CaseInsensitive)) l.presentations.append(folder + u'/' + f); else l.others.append(f);
        out.libraries.append(l);
    }
    out.themes = themeFolders();
    QStringList media;
    auto count = [&](Category c, const QString &path, auto read) -> decltype(read(QByteArray()).items) {
        const auto d = settings(path);
        out.counts[c] += 0;
        if (!d) return {};
        try { auto r = read(*d); out.counts[c] += int(r.items.size()); return r.items; }
        catch (const Failure &) { out.problems.append(u"The file "_s + path + u" could not be read."_s); return {}; }
    };
    count(Category::Playlists, u"Playlists/Library"_s, playlists);
    for (const auto &[f, audio] : {std::pair(u"Playlists/Media"_s, false), std::pair(u"Playlists/Audio"_s, true)})
        for (const auto &l : count(Category::MediaPlaylists, f, [audio = audio](const QByteArray &d) { return mediaPlaylists(d, audio); })) for (const auto &i : l.items) media.append(i.path);
    const auto macros = count(Category::Macros, u"Configuration/Macros"_s, [](const QByteArray &d) { return propresenter::macros(d, [](const ProAction &a) { return mediaItem(a); }); });
    count(Category::Props, u"Configuration/Props"_s, [&](const QByteArray &d) { if (const auto w = WireMessage::parse(d)) for (const auto &r : medialink::references(*w)) media.append(medialink::here(r)); return props(d); });
    count(Category::Timers, u"Configuration/Timers"_s, timers);
    count(Category::Groups, u"Configuration/Groups"_s, groups);
    count(Category::Labels, u"Configuration/Labels"_s, labels);
    count(Category::ClearGroups, u"Configuration/ClearGroups"_s, clearGroups);
    count(Category::StageLayouts, u"Configuration/Stage"_s, stageLayouts);
    if (const auto d = settings(u"Configuration/Workspace"_s)) {
        if (const auto w = WireMessage::parse(*d)) { const auto s = screens(*w, [](const QString &, const QString &) { return std::optional<ThemeReference>(); }); out.counts[Category::Screens] = int(s.screens.size()); out.counts[Category::Looks] = int(s.looks.size() + w->messages(4).size()); }
        else out.problems.append(u"The file Configuration/Workspace could not be read."_s);
    }
    // Slides are read last, because there are many.
    MacroUses uses;
    int done = 0;
    const int total = out.presentationCount();
    for (const auto &l : out.libraries) for (const auto &u : l.presentations) {
        sign.check();
        const auto d = files::read(u);
        if (const auto p = d ? ProPresentation::parse(*d) : std::nullopt) {
            macroUses(*p, uses);
            if (d->contains("file:")) for (const auto &r : medialink::references(*p)) media.append(medialink::here(r));
        } else out.damaged.append(QFileInfo(u).fileName());
        if (++done % 10 == 0) tell(progress, u"Reading presentations"_s, done, total);
    }
    QSet<QString> known;
    for (const auto &m : macros) known.insert(m.id.toUpper());
    for (auto i = uses.cbegin(); i != uses.cend(); ++i) {
        if (known.contains(i.key())) continue;
        Inventory::Missing m{i.key(), {}, 0};
        int most = 0;
        for (auto n = i->cbegin(); n != i->cend(); ++n) { m.uses += n.value(); if (n.value() > most || (n.value() == most && n.key() < m.name)) { most = n.value(); m.name = n.key(); } }
        out.missingMacros.append(m);
    }
    std::sort(out.missingMacros.begin(), out.missingMacros.end(), [](const auto &a, const auto &b) { return a.uses != b.uses ? a.uses > b.uses : a.id < b.id; });
    QSet<QString> seen;
    std::sort(media.begin(), media.end());
    for (const auto &u : std::as_const(media)) {
        if (seen.contains(medialink::key(u)) || mediaKind(QFileInfo(u).suffix()) == MediaKind::Other) continue;
        seen.insert(medialink::key(u));
        if (const QFileInfo f(u); f.isFile()) { out.mediaFiles.append(u); out.mediaBytes += f.size(); } else ++out.missingMedia;
    }
    return out;
}

// MARK: Copying

namespace {

QString key(const QString &s) { return s.normalized(QString::NormalizationForm_C).toLower(); }
template<class T> bool sameKey(const T &a, const T &b) { if constexpr (std::is_same_v<T, QString>) return !a.compare(b, Qt::CaseInsensitive); else return a == b; }
template<class T> void renew(T &x) { if constexpr (std::is_same_v<decltype(x.id), QString>) x.id = newProID(); else x.id = QUuid::createUuid(); }
template<class T> QJsonObject bare(const T &x) { auto o = json::write(x).toObject(); o.remove(u"id"_s); o.remove(u"name"_s); return o; }
QString are(qsizetype n) { return n == 1 ? u"is"_s : u"are"_s; }

/// Pictures that belong to a theme are looked for next to the copy, so it keeps working without ProPresenter.
QByteArray localised(const QByteArray &data, const QString &assets, const QString &target)
{
    auto m = WireMessage::parse(data);
    if (!m) return data;
    const int n = medialink::replace(*m, [&](const MediaReference &r) { return !r.name().isEmpty() && QFileInfo::exists(assets + u'/' + r.name()) ? std::optional(QUrl::fromLocalFile(target + u'/' + r.name())) : std::nullopt; });
    return n > 0 ? m->encoded() : data;
}
void copyFolder(const QString &from, const QString &to)
{
    const QDir base(from);
    filesBelow(from, [&](const QFileInfo &f) {
        const QString t = to + u'/' + base.relativeFilePath(f.filePath());
        QDir().mkpath(QFileInfo(t).path());
        QFile file(f.filePath());
        if (!file.copy(t)) throw Failure(Failure::Kind::Disk, file.errorString());
        return true;
    });
}

struct Importer {
    const Source &source;
    const Inventory &inventory;
    const Options &options;
    AppContext *context;
    const StopSign &sign;
    const ProgressReport &progress;
    Workspace &ws = *context->workspace();
    Report report = Report(u"Import from ProPresenter"_s);
    /// Presentation path in ProPresenter, from “Libraries” down → our file. The same for media and themes that were renamed.
    QHash<QString, QString> files_, media, themeNames;

    bool wants(Category c) const { return options.categories.contains(c); }

    void copyMedia()
    {
        const auto &l = inventory.mediaFiles;
        int copied = 0, same = 0, failed = 0;
        for (qsizetype i = 0; i < l.size(); ++i) {
            sign.check();
            tell(progress, u"Copying media"_s, i, l.size());
            // Files that share a name but not their content are always both kept, whatever is chosen for presentations.
            try {
                const auto r = safecopy::copy(l[i], ws.mediaPath(), {}, ConflictPolicy::KeepBoth, ws.backupsPath());
                (r.outcome == safecopy::Outcome::Identical ? same : copied) += 1;
                media.insert(l[i], r.path);
            } catch (const Failure &e) { ++failed; report.add(Level::Failed, QFileInfo(l[i]).fileName(), e.text()); }
        }
        report.add(Level::Done, u"Media files: "_s + tally({{copied, u"copied"_s}, {same, u"already here"_s}}), failed ? plural(failed, "file") + u" could not be copied."_s : QString());
    }
    enum class Theme { Copied, Same, Kept };
    Theme copyTheme(const QString &name)
    {
        const QString from = source.file(u"Themes/"_s + name), base = ws.themesPath() + u'/' + name;
        const auto data = files::read(from + u"/Theme"_s);
        if (!data) throw Failure(Failure::Kind::Missing, name);
        if (!ProTheme::parse(*data)) throw Failure(Failure::Kind::Unreadable, name);
        auto final = [&](const QString &folder) { return localised(*data, from + u"/Assets"_s, folder + u"/Assets"_s); };
        auto isSame = [&](const QString &folder) { const auto now = files::read(folder + u"/Theme"_s); return now && (*now == *data || *now == final(folder)); };
        QString to = base;
        themeNames.insert(name, name);
        const bool exists = QFileInfo::exists(to);
        if (exists && isSame(to)) return Theme::Same;
        if (exists && options.policy == ConflictPolicy::Skip) return Theme::Kept;
        if (exists && options.policy == ConflictPolicy::KeepBoth) for (int n = 2;; ++n) {
            to = base + u' ' + QString::number(n);
            themeNames.insert(name, name + u' ' + QString::number(n));
            if (!QFileInfo::exists(to)) break;
            if (isSame(to)) return Theme::Same;
        }
        // Built aside, then moved into place in one step.
        struct Part { QString path; ~Part() { QDir(path).removeRecursively(); } } part{ws.themesPath() + u"/.amvon-"_s + newProID()};
        if (!QDir().mkpath(part.path) || !QDir().mkpath(QFileInfo(to).path())) throw Failure(Failure::Kind::Disk, u"The folder for the theme could not be made."_s);
        copyFolder(from + u"/Assets"_s, part.path + u"/Assets"_s);
        writeFile(part.path + u"/Theme"_s, final(to));
        if (exists && options.policy == ConflictPolicy::Replace) { // the old theme goes to Backups
            const QString old = ws.backupsPath() + u"/Themes"_s;
            QDir().mkpath(old);
            if (!safecopy::move(to, files::freePath(old, QFileInfo(to).fileName() + u' ' + safecopy::stamp(), QString()))) throw Failure(Failure::Kind::Disk, u"The theme in Amvon is in use."_s);
        }
        if (!safecopy::move(part.path, to)) throw Failure(Failure::Kind::Disk, u"The theme could not be moved into its place."_s);
        return Theme::Copied;
    }
    void copyThemes(const QStringList &l)
    {
        int copied = 0, same = 0;
        QStringList kept;
        for (qsizetype i = 0; i < l.size(); ++i) {
            sign.check();
            tell(progress, u"Copying themes"_s, i, l.size());
            try {
                switch (copyTheme(l[i])) { case Theme::Copied: ++copied; break; case Theme::Same: ++same; break; case Theme::Kept: kept.append(l[i]); break; }
            } catch (const Failure &e) { report.add(Level::Failed, u"Theme “"_s + l[i] + u"”"_s, e.text()); }
        }
        report.add(Level::Done, u"Themes: "_s + tally({{copied, u"copied"_s}, {same, u"already here"_s}}));
        if (!kept.isEmpty()) report.add(Level::Skipped, plural(kept.size(), "theme") + u" that differ in Amvon"_s, kept.join(u", "_s));
    }
    void copyLibraries()
    {
        QList<Inventory::Library> l;
        for (const auto &x : inventory.libraries) if (!options.libraries || options.libraries->contains(x.name)) l.append(x);
        qsizetype done = 0, total = 0;
        for (const auto &x : l) total += x.presentations.size();
        for (const auto &x : l) {
            int copied = 0, same = 0, replaced = 0;
            QStringList kept, unreadable;
            // Names made on a Mac may hold what Windows does not allow.
            const QString folder = ws.librariesPath() + u'/' + files::safeName(x.name);
            QDir().mkpath(folder);
            for (const auto &u : x.presentations) {
                if (sign.isOn()) break;
                tell(progress, u"Copying “"_s + x.name + u"”"_s, done++, total);
                const QString file = QFileInfo(u).fileName();
                try {
                    const auto d = files::read(u);
                    if (!d || !ProPresentation::parse(*d)) unreadable.append(file);
                    const auto r = safecopy::copy(u, folder, {}, options.policy, ws.backupsPath());
                    switch (r.outcome) {
                    case safecopy::Outcome::Copied: ++copied; break;
                    case safecopy::Outcome::Identical: ++same; break;
                    case safecopy::Outcome::Kept: kept.append(QFileInfo(r.path).completeBaseName()); break;
                    case safecopy::Outcome::Replaced: ++replaced; work::onMain([&] { if (auto *o = context->documents()->opened(r.path)) o->reloadFromDisk(); }); break;
                    }
                    files_.insert(key(x.name + u'/' + file), r.path);
                } catch (const Failure &e) { report.add(Level::Failed, file, e.text()); }
            }
            report.add(Level::Done, u"Library “"_s + x.name + u"”: "_s + tally({{copied, u"copied"_s}, {replaced, u"replaced"_s}, {same, u"already here"_s}}));
            if (!kept.isEmpty()) report.add(Level::Skipped, plural(kept.size(), "presentation") + u" in “"_s + x.name + u"” that differ in Amvon"_s, kept.join(u", "_s));
            if (!unreadable.isEmpty()) report.add(Level::Note, plural(unreadable.size(), "presentation") + u" copied as they are, but damaged or of an unknown version"_s, unreadable.join(u", "_s));
            if (!x.others.isEmpty()) report.add(Level::Skipped, plural(x.others.size(), "file") + u" in “"_s + x.name + u"” that "_s + (x.others.size() == 1 ? u"is not a presentation"_s : u"are not presentations"_s), x.others.join(u", "_s));
            sign.check();
        }
    }

    // MARK: Settings, in the main thread

    void notes(const QStringList &l) { QSet<QString> seen; for (const auto &x : l) if (!seen.contains(x)) { seen.insert(x); report.add(Level::Note, x); } }
    /// Adds converted things to a list by identifier, following the chosen policy.
    template<class T> void merge(const QList<T> &items, Store<T> &store, Category category, bool front = false)
    {
        auto list = store.items();
        QList<T> fresh;
        int replaced = 0, same = 0;
        QStringList kept;
        for (const T &x : items) {
            const auto at = std::find_if(list.begin(), list.end(), [&](const T &y) { return sameKey(x.id, y.id); });
            if (at == list.end()) { fresh.append(x); continue; }
            if (*at == x) { ++same; continue; }
            if (options.policy == ConflictPolicy::Skip) kept.append(x.name);
            else if (options.policy == ConflictPolicy::Replace) { *at = x; ++replaced; }
            else {
                // A copy made by an earlier run is recognised by everything except its name and identifier.
                if (std::any_of(list.cbegin(), list.cend(), [&](const T &y) { return y.name.startsWith(x.name + u' ') && bare(y) == bare(x); })) { ++same; continue; }
                T c = x;
                renew(c);
                const auto taken = [&](const QString &n) { const auto is = [&](const T &y) { return y.name == n; }; return std::any_of(list.cbegin(), list.cend(), is) || std::any_of(fresh.cbegin(), fresh.cend(), is); };
                for (int n = 2;; ++n) { c.name = x.name + u' ' + QString::number(n); if (!taken(c.name)) break; }
                fresh.append(c);
            }
        }
        store.set(front ? fresh + list : list + fresh);
        store.save();
        if (items.isEmpty()) return;
        if (fresh.size() + replaced + same > 0) report.add(Level::Done, title(category) + u": "_s + tally({{int(fresh.size()), u"added"_s}, {replaced, u"replaced"_s}, {same, u"already here"_s}}));
        if (!kept.isEmpty()) report.add(Level::Skipped, title(category) + u": "_s + plural(kept.size(), "item") + u" that differ in Amvon"_s, kept.join(u", "_s));
    }
    template<class T, class F> void convert(const QString &path, Category category, Store<T> &store, F read)
    {
        const auto d = source.settings(path);
        if (!d) return;
        try { const Converted<T> r = read(*d); merge(r.items, store, category); notes(r.notes); }
        catch (const Failure &) { report.add(Level::Failed, title(category), u"The file "_s + path + u" could not be read, so nothing was taken from it."_s); }
    }
    /// Groups and labels have no identifier of their own in our model; the name decides.
    template<class F> void named(const QString &path, Category category, Store<NamedColor> &store, F read)
    {
        const auto d = source.settings(path);
        if (!d) return;
        Converted<NamedColor> r;
        try { r = read(*d); } catch (const Failure &) { report.add(Level::Failed, title(category), u"The file "_s + path + u" could not be read."_s); return; }
        // A list nobody has changed yet has no file of its own; the user's own groups then take its place.
        const bool untouched = category == Category::Groups && !r.items.isEmpty() && !QFileInfo::exists(store.path());
        auto list = untouched ? QList<NamedColor>() : store.items();
        int added = 0, replaced = 0, same = 0;
        QStringList kept;
        for (const auto &x : r.items) {
            const auto at = std::find_if(list.begin(), list.end(), [&](const NamedColor &y) { return !y.name.compare(x.name, Qt::CaseInsensitive); });
            if (at == list.end()) { list.append(x); ++added; }
            else if (*at == x) ++same;
            else if (options.policy == ConflictPolicy::Replace) { *at = x; ++replaced; }
            else kept.append(x.name); // two groups of one name would be useless
        }
        store.set(list);
        store.save();
        if (added + replaced + same > 0) report.add(Level::Done, title(category) + u": "_s + tally({{added, u"added"_s}, {replaced, u"replaced"_s}, {same, u"already here"_s}}));
        if (!kept.isEmpty()) report.add(Level::Skipped, title(category) + u": kept the Amvon version"_s, kept.join(u", "_s));
    }
    void clearing()
    {
        convert(u"Configuration/ClearGroups"_s, Category::ClearGroups, ws.clearGroups, propresenter::clearGroups);
        // The “All” group of a new workspace steps aside when an imported one does the same.
        LayerSet all;
        for (const auto l : allLayers) if (l != OutputLayer::Mask) all.insert(l);
        auto list = ws.clearGroups.items();
        if (std::count_if(list.cbegin(), list.cend(), [&](const ClearGroupSpec &g) { return g.layers == all; }) < 2) return;
        for (qsizetype i = 0; i < list.size(); ++i) if (list[i].name == u"All" && list[i].layers == all && list[i].symbol == ClearGroupSpec().symbol) { list.removeAt(i); ws.clearGroups.set(list); ws.clearGroups.save(); return; }
    }
    void macros()
    {
        convert(u"Configuration/Macros"_s, Category::Macros, ws.macros, [&](const QByteArray &d) { return propresenter::macros(d, [&](const ProAction &a) { auto i = mediaItem(a); if (i) i->path = media.value(i->path, i->path); return i; }); });
        QList<Inventory::Missing> missing;
        for (const auto &m : inventory.missingMacros) if (!std::any_of(ws.macros.items().cbegin(), ws.macros.items().cend(), [&](const MacroSpec &x) { return sameKey(x.id, m.id); })) missing.append(m);
        if (missing.isEmpty()) return;
        QStringList list;
        for (const auto &m : missing) list.append(u"“"_s + m.name + u"” ("_s + plural(m.uses, "slide action") + u')');
        const QString exist = missing.size() == 1 ? u"exists"_s : u"exist"_s;
        if (!options.createsMissingMacros) { report.add(Level::Note, u"Slides call "_s + plural(missing.size(), "macro") + u" that no longer "_s + exist + u" in ProPresenter"_s, list.join(u", "_s)); return; }
        ws.macros.edit([&](auto &l) { for (const auto &m : missing) { MacroSpec s; s.name = m.name.isEmpty() ? u"Unnamed macro"_s : m.name; s.id = m.id; s.collection = u"From slides"_s; l.append(s); } });
        ws.macros.save();
        report.add(Level::Note, plural(missing.size(), "macro") + u" that slides call no longer "_s + exist + u" in ProPresenter"_s, u"Empty macros with the same identifiers were created, so the slides will run whatever you put into them: "_s + list.join(u", "_s) + u'.');
    }
    PropSpec relinked(PropSpec p) const
    {
        if (auto m = WireMessage::parse(p.slide)) if (medialink::replace(*m, [&](const MediaReference &r) { const QString to = media.value(medialink::here(r)); return to.isEmpty() ? std::nullopt : std::optional(QUrl::fromLocalFile(to)); }) > 0) p.slide = m->encoded();
        return p;
    }
    /// Finds which of our themes a stored path means, and the slide in it.
    std::optional<ThemeReference> theme(const QString &path, const QString &slide) const
    {
        const QString name = themeName(path), ours = themeNames.value(name, name);
        const auto t = name.isEmpty() ? std::nullopt : ws.theme(ours);
        if (t) for (const auto &s : t->slides) if (sameKey(s.id(), slide)) return ThemeReference{ours, s.id()};
        return std::nullopt;
    }
    /// A Look is useless without its theme, so that theme comes along even if themes were not chosen.
    void themesOfLooks()
    {
        const auto d = wants(Category::Looks) ? source.settings(u"Configuration/Workspace"_s) : std::nullopt;
        const auto w = d ? WireMessage::parse(*d) : std::nullopt;
        if (!w) return;
        QStringList needed;
        for (const auto &l : w->messages(2) + w->messages(3)) for (const auto &s : l.messages(3)) if (const auto f = s.message(5)) {
            const QString n = themeName(f->string(1).value_or(QString()));
            if (!n.isEmpty() && !themeNames.contains(n) && !needed.contains(n) && QFileInfo::exists(source.file(u"Themes/"_s + n + u"/Theme"_s))) needed.append(n);
        }
        needed.sort();
        if (!needed.isEmpty()) copyThemes(needed);
    }
    void screensAndLooks()
    {
        const auto d = source.settings(u"Configuration/Workspace"_s);
        if (!d) return;
        const auto w = WireMessage::parse(*d);
        if (!w) { report.add(Level::Failed, u"Screens and Looks"_s, u"The file Configuration/Workspace could not be read."_s); return; }
        const auto r = propresenter::screens(*w, [&](const QString &p, const QString &s) { return theme(p, s); });
        auto among = [](const auto &list, const QUuid &id) { return std::any_of(list.cbegin(), list.cend(), [&](const auto &x) { return x.id == id; }); };
        if (wants(Category::Screens)) {
            // The two screens a new workspace starts with make room if nobody has set them up.
            QList<ScreenSpec> untouched;
            for (const auto &s : ws.screens.items()) {
                const bool used = std::any_of(ws.looks.items().cbegin(), ws.looks.items().cend(), [&](const LookSpec &l) { return l.screens.contains(s.id); });
                if (!among(r.screens, s.id) && (s.name == u"Main" || s.name == u"Stage") && s.outputs == QList<OutputTarget>{OutputTarget()} && !s.stageLayout && !used) untouched.append(s);
            }
            merge(r.screens, ws.screens, Category::Screens, true);
            const bool hasAudience = std::any_of(r.screens.cbegin(), r.screens.cend(), [](const ScreenSpec &s) { return !s.isStage; }), hasStage = std::any_of(r.screens.cbegin(), r.screens.cend(), [](const ScreenSpec &s) { return s.isStage; });
            untouched.removeIf([&](const ScreenSpec &s) { return !(s.isStage ? hasStage : hasAudience); });
            if (!untouched.isEmpty()) { ws.screens.edit([&](auto &l) { l.removeIf([&](const ScreenSpec &s) { return among(untouched, s.id); }); }); ws.screens.save(); }
            report.add(Level::Note, u"Outputs stay off"_s, u"Check which display each screen uses before turning Audience or Stage on."_s);
        }
        if (wants(Category::Looks)) {
            merge(propresenter::masks(*w).items, ws.masks, Category::Looks);
            QList<LookSpec> blank;
            for (const auto &l : ws.looks.items()) if (l.name == u"Default" && l.screens.isEmpty() && !among(r.looks, l.id)) blank.append(l);
            merge(r.looks, ws.looks, Category::Looks, true);
            if (!r.looks.isEmpty() && !blank.isEmpty()) { ws.looks.edit([&](auto &l) { l.removeIf([&](const LookSpec &x) { return among(blank, x.id); }); }); ws.looks.save(); }
            const auto at = options.usesLiveLook && r.liveLook ? ws.looks.indexOf(*r.liveLook) : -1;
            if (at >= 0) {
                ws.looks.edit([&](auto &l) { l.move(at, 0); });
                ws.looks.save();
                const LookSpec live = ws.looks.items().first();
                if (context->live()->activeLayers().isEmpty()) context->live()->setLook(live.id);
                else report.add(Level::Note, u"The look was copied but not switched on, because something is on air"_s);
                for (auto s = live.screens.cbegin(); s != live.screens.cend(); ++s) if (s->theme) { // say it plainly: this is what makes the songs look right
                    const auto *screen = ws.screens.find(s.key());
                    int n = 1;
                    if (const auto t = ws.theme(s->theme->theme)) for (qsizetype i = 0; i < t->slides.size(); ++i) if (t->slides[i].id() == s->theme->slideID) n = int(i) + 1;
                    report.add(Level::Done, u"Look “"_s + live.name + u"” shows songs on “"_s + (screen ? screen->name : u"a screen"_s) + u"” in the theme “"_s + s->theme->theme + u"”, slide "_s + QString::number(n));
                }
            }
        }
        notes(r.notes);
    }
    void playlists()
    {
        const auto d = source.settings(u"Playlists/Library"_s);
        if (!d) return;
        Converted<Playlist> r;
        try { r = propresenter::playlists(*d); } catch (const Failure &) { report.add(Level::Failed, u"Playlists"_s, u"The file Playlists/Library could not be read."_s); return; }
        QStringList missing;
        for (auto &p : r.items) for (auto &i : p.items) {
            using K = PlaylistItem::Content::Kind;
            if (i.content.kind == K::Presentation) {
                // The end of the path decides, so playlists from another computer work too.
                const QString tail = QString(i.content.path).replace(u'\\', u'/').section(u'/', -2);
                QString target = files_.value(key(tail));
                if (target.isEmpty()) target = ws.librariesPath() + u'/' + files::safeName(tail.section(u'/', 0, -2)) + u'/' + files::safeName(tail.section(u'/', -1));
                if (const QString n = QFileInfo(target).completeBaseName(); !QFileInfo::exists(target) && !missing.contains(n)) missing.append(n);
                i.content.path = target;
            } else if (i.content.kind == K::Media) i.content.path = media.value(i.content.path, i.content.path);
        }
        merge(r.items, ws.playlists, Category::Playlists);
        missing.sort();
        if (!missing.isEmpty()) report.add(Level::Note, u"Playlists mention "_s + plural(missing.size(), "presentation") + u" that "_s + are(missing.size()) + u" not in the copied libraries"_s, missing.join(u", "_s));
        notes(r.notes);
    }
    void mediaLists()
    {
        for (const auto &[file, audio] : {std::pair(u"Playlists/Media"_s, false), std::pair(u"Playlists/Audio"_s, true)}) convert(file, Category::MediaPlaylists, ws.media, [&, audio = audio](const QByteArray &d) {
            auto r = mediaPlaylists(d, audio);
            int gone = 0;
            for (auto &l : r.items) for (auto &i : l.items) { i.path = media.value(i.path, i.path); gone += !QFileInfo::exists(i.path); }
            if (gone) r.notes.append(plural(gone, "file") + u" of the "_s + (audio ? u"audio"_s : u"media"_s) + u" playlists "_s + are(gone) + u" not on this computer. Missing media can look for them."_s);
            return r;
        });
    }
    /// Names what exists in the source and has no place here.
    void leftOut()
    {
        auto filled = [&](const QString &f, qint64 empty) { return QFileInfo(source.file(f)).size() > empty; };
        auto message = [&](const QString &f) { const auto d = source.settings(f); return d ? WireMessage::parse(*d) : std::nullopt; };
        if (const auto m = message(u"Configuration/KeyMappings"_s); m && std::any_of(m->fields.cbegin(), m->fields.cend(), [](const auto &f) { return f.number > 1; })) report.add(Level::Skipped, u"Changed keyboard shortcuts"_s, u"Set them again in Amvon."_s);
        if (filled(u"Configuration/CommunicationDevices"_s, 2)) report.add(Level::Skipped, u"Connected devices"_s, u"Their settings belong to ProPresenter; add the devices again in Amvon."_s);
        if (filled(u"Configuration/CCLI"_s, 0)) report.add(Level::Skipped, u"Copyright display settings"_s, u"Amvon does not have this feature. The licence details inside songs are kept."_s);
        if (filled(u"Playlists/PlaylistTemplates"_s, 0)) report.add(Level::Skipped, u"Playlist templates"_s, u"Their format could not be checked on a real file."_s);
        if (const auto w = message(u"Configuration/Workspace"_s)) {
            if (w->has(5)) report.add(Level::Skipped, u"Video inputs"_s, u"Cameras are chosen again in Amvon, because their identifiers differ."_s);
            if (w->has(7) || w->has(10) || w->has(11)) report.add(Level::Skipped, u"Audio device settings"_s, u"Choose the devices in the settings of Amvon."_s);
        }
    }
    void settings()
    {
        if (wants(Category::Groups)) named(u"Configuration/Groups"_s, Category::Groups, ws.groupColors, propresenter::groups);
        if (wants(Category::Labels)) named(u"Configuration/Labels"_s, Category::Labels, ws.slideLabels, propresenter::labels);
        if (wants(Category::Timers)) convert(u"Configuration/Timers"_s, Category::Timers, ws.timers, propresenter::timers);
        if (wants(Category::ClearGroups)) clearing();
        if (wants(Category::Props)) convert(u"Configuration/Props"_s, Category::Props, ws.props, [&](const QByteArray &d) { auto r = propresenter::props(d); if (options.copiesMedia) for (auto &p : r.items) p = relinked(p); return r; });
        if (wants(Category::StageLayouts)) convert(u"Configuration/Stage"_s, Category::StageLayouts, ws.stageLayouts, propresenter::stageLayouts);
        if (wants(Category::Macros)) macros();
        if (wants(Category::Screens) || wants(Category::Looks)) screensAndLooks();
        if (wants(Category::Playlists)) playlists();
        if (wants(Category::MediaPlaylists)) mediaLists();
        leftOut();
    }
    Report run()
    {
        const auto real = [](const QString &p) { const QString c = QFileInfo(p).canonicalFilePath(); return medialink::key(c.isEmpty() ? files::standard(p) : c) + u'/'; };
        const QString a = real(source.root), b = real(ws.root);
        if (a.startsWith(b) || b.startsWith(a)) { report.add(Level::Failed, u"The Amvon workspace and the ProPresenter folder are inside each other"_s, u"Nothing was copied."_s); return report; }
        work::onMain([&] { context->documents()->saveAll(); });
        try {
            if (options.copiesMedia) copyMedia();
            if (wants(Category::Themes)) { QStringList l; for (const auto &t : inventory.themes) if (!options.themes || options.themes->contains(t)) l.append(t); copyThemes(l); }
            if (wants(Category::Libraries)) copyLibraries();
            sign.check();
            themesOfLooks();
            tell(progress, u"Converting settings"_s);
            work::onMain([&] { ws.reloadLibraries(); settings(); });
        } catch (const Stopped &) {
            report.cancelled = true;
            report.add(Level::Note, u"Stopped by you"_s, u"What had been copied by then stays."_s);
            work::onMain([&] { ws.reloadLibraries(); });
        }
        return report;
    }
};
}

Report import(const Source &source, const Inventory &inventory, const Options &options, AppContext *context, const StopSign &sign, const ProgressReport &progress) { return Importer{source, inventory, options, context, sign, progress}.run(); }

} // namespace amvon::propresenter
