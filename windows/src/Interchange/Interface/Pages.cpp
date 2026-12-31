#include "Pages.h"
#include "Core/Desktop.h"
#include <QDir>
#include <QQmlEngine>

using namespace Qt::StringLiterals;

namespace amvon {

QString pathTitle(const QString &path)
{
#ifndef Q_OS_WIN
    if (const QString home = QDir::homePath(); path.startsWith(home + u'/')) return u'~' + path.mid(home.size());
#endif
    return QDir::toNativeSeparators(path);
}

static PagesModel *onePages = nullptr;
static const char *const ids[] = {"propresenter", "text", "files", "export", "media", "backups"};

PagesModel::PagesModel(InterchangeModel *m) : model(*m), keeper(m->context, &m->settings), source(this), draft(this), files(this), exports(this), media(this), backups(this)
{
    onePages = this;
    for (const char *i : ids) jobs.insert(QLatin1String(i), new Job(this));
    connect(m, &InterchangeModel::optionsChanged, &draft, [this] { if (!draft.text.isEmpty()) emit draft.changed(); });
    connect(m, &InterchangeModel::themesChanged, &draft, [this] { if (!draft.text.isEmpty()) emit draft.changed(); });
    if (const QString p = launch::option("--page"); jobs.contains(p)) id = p;
}
PagesModel::~PagesModel() { if (onePages == this) onePages = nullptr; }
PagesModel *PagesModel::create(QQmlEngine *, QJSEngine *) { QQmlEngine::setObjectOwnership(onePages, QQmlEngine::CppOwnership); return onePages; }
Job *PagesModel::job(const QString &page) { auto *j = jobs.value(page); QQmlEngine::setObjectOwnership(j, QQmlEngine::CppOwnership); return j; }
void PagesModel::setPage(const QString &v) { if (v == id || !jobs.contains(v)) return; id = v; emit pageChanged(); }
void PagesModel::open(const QString &p) { setPage(p); model.context->ui()->openWindow(QLatin1String(window)); }
QVariantList PagesModel::pages() const
{
    const auto p = [](const char *id, const QString &title, const QString &symbol) { return QVariantMap{{u"id"_s, QLatin1String(id)}, {u"title"_s, title}, {u"symbol"_s, symbol}}; };
    return {p(ids[0], u"From ProPresenter"_s, u"tray.and.arrow.down"_s), p(ids[1], u"Paste text"_s, u"text.badge.plus"_s), p(ids[2], u"Files"_s, u"folder"_s),
            p(ids[3], u"Export"_s, u"square.and.arrow.up"_s), p(ids[4], u"Missing media"_s, u"photo.badge.exclamationmark"_s), p(ids[5], u"Backups"_s, u"clock.arrow.circlepath"_s)};
}
QVariantList PagesModel::policies() const
{
    QVariantList l;
    for (const auto p : {ConflictPolicy::Skip, ConflictPolicy::Replace, ConflictPolicy::KeepBoth}) l.append(QVariantMap{{u"value"_s, int(p)}, {u"id"_s, json::write(p).toString()}, {u"title"_s, title(p)}});
    return l;
}
/// {id, title, help} of choices that are stored by name.
static QVariantMap choice(const QString &id, const QString &title, const QString &help = {}) { return {{u"id"_s, id}, {u"value"_s, id}, {u"title"_s, title}, {u"help"_s, help}}; }
QVariantList PagesModel::pairings() const
{
    using P = LyricOptions::Pairing;
    QVariantList l;
    for (const auto p : {P::Alphabet, P::Lines, P::Blocks, P::Separate}) l.append(choice(json::write(p).toString(), title(p), help(p)));
    return l;
}
QVariantList PagesModel::slideModes() const
{
    return {choice(u"layout"_s, u"Keep the layout"_s, u"Texts and pictures stay where they are on the slide."_s), choice(u"text"_s, u"Text only"_s, u"The words go into one text box per slide, in the style you choose."_s)};
}
QVariantList PagesModel::schedules() const
{
    using S = InterchangeSettings::Schedule;
    QVariantList l;
    for (const auto s : {S::Off, S::Hourly, S::Daily, S::Weekly}) l.append(choice(json::write(s).toString(), title(s)));
    return l;
}
QString PagesModel::folderTitle(const QString &path) const { return path.isEmpty() ? u"Inside the workspace"_s : pathTitle(path); }
void PagesModel::chooseBackupFolder()
{
    desktop::Choice c;
    c.title = u"Choose a folder for backups, best on another disk"_s; c.folder = true;
    desktop::choose(c, [this](const QStringList &l) { model.change([&](InterchangeSettings &s) { s.backupFolder = l.value(0); }); });
}

} // namespace amvon
