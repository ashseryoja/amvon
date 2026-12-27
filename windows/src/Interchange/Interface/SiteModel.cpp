#include "SiteModel.h"
#include "BibleModel.h"

using namespace Qt::StringLiterals;

namespace amvon {

void SiteModel::start() { cancel(); target.reset(); open_ = true; emit changed(); }
void SiteModel::checkFirst() { if (bible->first()) if (const auto *i = bible->model->shelf.list.find(bible->first()->info.id)) check(*i); }
void SiteModel::check(const BibleInfo &i) { cancel(); if (!i.site) return; target = i; open_ = true; load(); }
void SiteModel::close() { cancel(); open_ = false; emit changed(); }
void SiteModel::cancel() { sign.stop(); sign = {}; busy = false; step_ = Step::Address; result.reset(); problem.clear(); saving = false; emit changed(); }
void SiteModel::fail(const QString &why) { busy = false; saving = false; step_ = Step::Address; problem = why; emit changed(); }

void SiteModel::load()
{
    if (busy) return;
    const QString typed = target && target->site ? *target->site : bible->model->options().bibleSite;
    problem.clear();
    std::optional<BibleSite> site;
    try { site.emplace(typed, get); } catch (const Failure &e) { fail(e.text()); return; }
    busy = true; now = {u"Looking at "_s + site->host(), 0, 0}; step_ = Step::Loading;
    emit changed(); emit ticked();
    const QPointer<SiteModel> alive(this);
    const ProgressReport tell = [alive, sign = sign](const Progress &p) {
        QMetaObject::invokeMethod(QCoreApplication::instance(), [alive, sign, p] { if (alive && !sign.isOn() && alive->step_ == Step::Loading) { alive->now = p; emit alive->ticked(); } }, Qt::QueuedConnection);
    };
    auto *shelf = &bible->model->shelf;
    const auto id = target ? std::optional<QUuid>(target->id) : std::nullopt;
    work::run(this, sign, [site = *site, tell, sign = sign, shelf, id] {
        const auto t = site.fetch(tell, sign);
        // What is there now, or the text the website was published with.
        const auto old = id ? shelf->load(*id) : BibleText();
        return std::pair<SiteText, BibleChanges>(t, BibleChanges(old ? old->bible : t.published, t.bible));
    }, [this, typed](const std::pair<SiteText, BibleChanges> &r) {
        if (target && r.second.isEmpty()) bible->model->shelf.noteChecked(target->id);
        if (!target) bible->model->change([&](auto &s) { s.bibleSite = typed.trimmed(); });
        busy = false; result = r; step_ = Step::Compared;
        emit changed();
    }, [this](const QString &e) { fail(e); });
}
void SiteModel::confirm()
{
    if (step_ != Step::Compared || !result || saving) return;
    saving = true; emit changed();
    auto *shelf = &bible->model->shelf;
    const Bible text = result->first.bible;
    if (target) {
        const QUuid id = target->id;
        work::run(this, sign, [shelf, id, text] { shelf->replace(id, text); }, [this, id] { bible->reload(id, [this] { close(); }); }, [this](const QString &e) { fail(e); });
        return;
    }
    try {
        const BibleSite site(bible->model->options().bibleSite);
        work::run(this, sign, [shelf, text, site] { return shelf->add(text, site.host(), {}, site.address.toString()); }, [this](const BibleShelf::Added &a) { bible->take(a.info, [this] { close(); }); }, [this](const QString &e) { fail(e); });
    } catch (const Failure &e) { fail(e.text()); }
}

QString SiteModel::count() const { return now.total > 0 ? counted(now.done) + u" of "_s + counted(now.total) : QString(); }
QString SiteModel::textName() const { return target ? target->name : result ? result->first.bible.name : QString(); }
QString SiteModel::textSize() const { return result ? plural(result->first.bible.books.size(), "book") + u", "_s + plural(result->first.bible.verseCount(), "verse") : QString(); }
QString SiteModel::ignoredText() const { return result && result->first.ignored > 0 ? plural(result->first.ignored, "damaged correction") + u" left out"_s : QString(); }
QString SiteModel::summary() const
{
    if (!result) return {};
    const auto &c = result->second;
    QStringList what;
    if (!c.verses.isEmpty()) what.append(plural(c.verses.size(), "verse") + u" in "_s + plural(c.chapters(), "chapter"));
    if (!c.names.isEmpty()) what.append(plural(c.names.size(), "book name"));
    return target ? u"Different on the website: "_s + what.join(u" and "_s) + u". Anyone can edit it, so look through the changes."_s
                  : u"Readers corrected "_s + what.join(u" and "_s) + u". Anyone can edit the website, so look through the changes."_s;
}
QVariantList SiteModel::rows() const
{
    QVariantList l;
    if (!result) return l;
    auto parts = [](bool there, const WordDifference::Parts &p) { return there ? QStringList{p.start, p.middle, p.end} : QStringList(); };
    for (const auto *list : {&result->second.names, &result->second.verses})
        for (const auto &c : *list) {
            const WordDifference d(c.before.value_or(QString()), c.after.value_or(QString()));
            l.append(QVariantMap{{u"title"_s, c.title}, {u"before"_s, parts(c.before.has_value(), d.before)}, {u"after"_s, parts(c.after.has_value(), d.after)}});
        }
    return l;
}

} // namespace amvon
