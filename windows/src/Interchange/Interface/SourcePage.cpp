#include "SourcePage.h"
#include "Pages.h"
#include "Core/Desktop.h"

using namespace Qt::StringLiterals;

namespace amvon {

using propresenter::Category;
using propresenter::Source;

void SourceModel::find()
{
    if (looked) return;
    looked = true;
    if (const QString p = launch::option("--source"); !p.isEmpty()) { if (Source::looksLikeWorkspace(p)) all = {Source(p)}; }
    else for (const auto &s : Source::discover()) if (!all.contains(s)) all.append(s);
    if (!source && !all.isEmpty()) source = all.first();
    emit changed();
    read();
}
void SourceModel::choose()
{
    desktop::Choice c;
    c.title = u"Choose the workspace folder of ProPresenter: it holds Libraries and Configuration"_s;
    c.folder = true;
    desktop::choose(c, [this](const QStringList &l) {
        const auto s = Source::inside(l.value(0));
        problem = s ? QString() : Failure(Failure::Kind::NoProPresenter, QFileInfo(l.value(0)).fileName()).text();
        if (!s) { emit changed(); if (inventory) pages->model.context->ui()->notices()->post(problem); return; }
        if (!all.contains(*s)) all.append(*s);
        use(s->root);
    });
}
void SourceModel::use(const QString &root)
{
    if (source && source->root == root && inventory) return;
    for (const auto &s : std::as_const(all)) if (s.root == root) { source = s; inventory.reset(); }
    emit changed();
    read();
}
void SourceModel::read()
{
    if (!source || inventory) return;
    pages->job(u"propresenter"_s)->run(u"Reading the workspace"_s, [this, s = *source](const ProgressReport &p, const StopSign &sign) -> std::optional<Report> {
        const auto i = s.inventory(sign, p);
        work::onMain([&] {
            if (source != s) return;
            inventory = i;
            options.libraries.emplace();
            for (const auto &l : i.libraries) options.libraries->insert(l.name);
            emit changed(); emit optionsChanged();
            if (launch::runs()) QTimer::singleShot(100, this, &SourceModel::start);
        });
        return {};
    });
}
int SourceModel::count(Category c) const
{
    if (!inventory) return 0;
    return c == Category::Libraries ? inventory->presentationCount() : c == Category::Themes ? int(inventory->themes.size()) : inventory->counts.value(c);
}
QVariantList SourceModel::sources() const { QVariantList l; for (const auto &s : all) l.append(QVariantMap{{u"name"_s, s.name()}, {u"root"_s, s.root}}); return l; }
QVariantList SourceModel::libraries() const { QVariantList l; if (inventory) for (const auto &x : inventory->libraries) l.append(QVariantMap{{u"name"_s, x.name}, {u"count"_s, counted(x.presentations.size())}}); return l; }
QVariantList SourceModel::parts() const
{
    QVariantList l;
    for (const auto c : propresenter::allCategories) if (c != Category::Libraries && count(c) > 0) l.append(QVariantMap{{u"id"_s, int(c)}, {u"title"_s, propresenter::title(c)}, {u"symbol"_s, propresenter::symbol(c)}, {u"count"_s, counted(count(c))}});
    return l;
}
QString SourceModel::nothing() const
{
    QStringList l;
    if (inventory) for (const auto c : propresenter::allCategories) if (c != Category::Libraries && count(c) == 0) l.append(propresenter::title(c).toLower());
    return l.isEmpty() ? QString() : u"None there: "_s + l.join(u", "_s);
}
QString SourceModel::media() const { return !inventory || inventory->mediaFiles.isEmpty() ? QString() : u"Copy "_s + plural(inventory->mediaFiles.size(), "media file") + u" too, "_s + byteSize(inventory->mediaBytes); }
QString SourceModel::macros() const { return !inventory || inventory->missingMacros.isEmpty() ? QString() : u"Add empty macros for "_s + counted(inventory->missingMacros.size()) + u" that slides call but ProPresenter lost"_s; }
QString SourceModel::note() const { return !inventory || inventory->damaged.isEmpty() ? u"ProPresenter’s own files stay as they are"_s : plural(inventory->damaged.size(), "file") + u" cannot be read"_s; }
void SourceModel::toggleLibrary(const QString &name)
{
    if (!options.libraries) options.libraries.emplace();
    if (!options.libraries->remove(name)) options.libraries->insert(name);
    emit optionsChanged();
}
void SourceModel::togglePart(int part)
{
    if (!options.categories.remove(Category(part))) options.categories.insert(Category(part));
    emit optionsChanged();
}
void SourceModel::start()
{
    if (!source || !inventory) return;
    auto o = options;
    if (o.libraries && o.libraries->isEmpty()) o.categories.remove(Category::Libraries);
    pages->job(u"propresenter"_s)->run(u"Copying"_s, [s = *source, i = *inventory, o, c = pages->model.context](const ProgressReport &p, const StopSign &sign) -> std::optional<Report> {
        return propresenter::import(s, i, o, c, sign, p);
    }, [this](const Report &) { pages->model.loadThemes(); });
}

} // namespace amvon
