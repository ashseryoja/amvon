#include "SlideLooks.h"
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QTextLayout>
#include <QThread>
#include <algorithm>

namespace amvon {

SlideLooks::SlideLooks(AppContext *c, const OptionsModel *o, QObject *parent) : QObject(parent), context(c), options(o)
{
    pool.setMaxThreadCount(qMax(1, QThread::idealThreadCount() / 4));
    pool.setThreadPriority(QThread::LowPriority);
    for (auto *t : {&styleSoon, &versesSoon}) { t->setSingleShot(true); connect(t, &QTimer::timeout, this, &SlideLooks::refresh); }
    styleSoon.setInterval(30);
    versesSoon.setInterval(200);
    auto soon = [this] { styleSoon.start(); };
    connect(options, &OptionsModel::styleWanted, this, &SlideLooks::refresh);
    connect(options, &OptionsModel::mediaWanted, this, &SlideLooks::collect);
    connect(c->live(), &LiveState::lookChanged, this, soon);
    connect(c->live(), &LiveState::scriptureLookChanged, this, [this] { versesSoon.start(); });
    connect(&c->workspace()->looks, &StoreBase::changed, this, soon);
    connect(&c->workspace()->screens, &StoreBase::changed, this, soon);
    if (qGuiApp) connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState s) { if (s == Qt::ApplicationActive) lookAtFiles(); });
    refresh();
}
SlideLooks::~SlideLooks()
{
    if (stop) stop->store(true);
    pool.clear();
    pool.waitForDone();
}
void SlideLooks::setSlides(const QList<SlideEntry> &entries)
{
    slides.clear();
    for (const auto &e : entries) if (!slides.contains(e.info->key)) slides.insert(e.info->key, {e.position, e.info});
    collect();
}
std::optional<ProSlide> SlideLooks::picture(const SlideInfo &i) const
{
    if (!i.slide) return std::nullopt;
    const auto f = facts(i);
    if (f && f->picture) return f->picture;
    return !f && slidework::needsPicture(i, lookOf(i), options->showsMedia()) ? std::optional(ProSlide()) : i.slide;
}
void SlideLooks::collect()
{
    struct Work { int position; QString key; std::shared_ptr<const SlideInfo> info; std::optional<ThemeLook> look; size_t hash; };
    const bool media = options->showsMedia();
    QList<Work> todo;
    for (auto i = slides.constBegin(); i != slides.constEnd(); ++i) {
        const auto &info = i->info;
        const auto &look = lookOf(*info);
        const size_t hash = qHashMulti(7, info->hash, look ? look->hash : 0, info->fits, media && info->backdrop.has_value(), info->media.size());
        if (const auto k = known.constFind(i.key()); k == known.constEnd() || k->hash != hash) todo.append({i->position, i.key(), info, look, hash});
    }
    known.removeIf([&](const auto &i) { return !slides.contains(i.key()); });
    if (todo.isEmpty()) return;
    std::sort(todo.begin(), todo.end(), [](const Work &a, const Work &b) { return a.position < b.position; });
    if (stop) stop->store(true);
    stop = std::make_shared<std::atomic_bool>(false);
    running = true;
    pool.start([this, todo, media, halt = stop, n = ++turn, c = context] {
        const slidework::Finder find = [c](const ProMedia &m) { return c->resolve(m); };
        for (qsizetype from = 0; from < todo.size(); from += 40) {
            QList<std::pair<QString, Known>> done;
            for (qsizetype i = from; i < qMin(from + 40, todo.size()); ++i) {
                if (halt->load()) return;
                const auto &w = todo[i];
                done.append({w.key, Known{w.hash, slidework::facts(*w.info, w.look, media, find)}});
            }
            const bool last = from + 40 >= todo.size();
            QMetaObject::invokeMethod(this, [this, done, n, last] { take(done, n); if (last && n == turn) running = false; }, Qt::QueuedConnection);
        }
    });
}
void SlideLooks::take(const QList<std::pair<QString, Known>> &done, quint64 n)
{
    if (n != turn) return;
    QHash<QString, Changes> news;
    for (const auto &[key, k] : done) {
        if (!slides.contains(key)) continue;
        const auto old = known.constFind(key);
        Changes c;
        const bool first = old == known.constEnd();
        if (first || old->facts.text != k.facts.text) c |= Words;
        if (first || old->facts.overflows != k.facts.overflows || old->facts.missing != k.facts.missing) c |= Signs;
        if (first ? k.facts.picture.has_value() : old->facts.picture != k.facts.picture) c |= Picture;
        known.insert(key, k);
        if (c) news.insert(key, c);
    }
    if (!news.isEmpty()) emit changed(news);
}
void SlideLooks::lookAtFiles()
{
    struct Work { QString key; size_t hash; std::shared_ptr<const SlideInfo> info; QStringList missing; };
    QList<Work> all;
    for (auto i = slides.constBegin(); i != slides.constEnd(); ++i) if (!i->info->media.isEmpty()) if (const auto k = known.constFind(i.key()); k != known.constEnd()) all.append({i.key(), k->hash, i->info, k->facts.missing});
    if (all.isEmpty()) return;
    pool.start([this, all, c = context] {
        const slidework::Finder find = [c](const ProMedia &m) { return c->resolve(m); };
        QList<std::pair<QString, size_t>> other;
        for (const auto &w : all) if (slidework::missing(*w.info, find) != w.missing) other.append({w.key, w.hash});
        if (other.isEmpty()) return;
        QMetaObject::invokeMethod(this, [this, other] {
            for (const auto &[key, hash] : other) if (const auto k = known.find(key); k != known.end() && k->hash == hash) k->hash = 0;
            collect();
        }, Qt::QueuedConnection);
    });
}
void SlideLooks::refresh()
{
    std::optional<ThemeReference> ref;
    if (options->usesTheme()) if (const auto s = options->previewScreen()) ref = context->look().screen(*s).theme;
    const auto slide = ref ? context->workspace()->themeSlide(ref) : std::nullopt;
    const auto next = slide ? std::optional(ThemeLook(*slide)) : std::nullopt;
    // Bible verses may have a look of their own, on every screen.
    const auto own = options->usesTheme() && context->live()->scriptureLook() ? std::optional(ThemeLook(*context->live()->scriptureLook(), true)) : std::nullopt;
    if (next == style && own == verses) return;
    style = next;
    verses = own;
    collect();
}
int SlideLooks::mostLines(qreal width, const QFont &font) const
{
    int most = 0;
    const QFontMetricsF m(font);
    for (const auto &k : known) {
        int n = 0;
        for (const auto &line : QStringView(k.facts.text).split(u'\n')) {
            // Only lines that may be too long are laid out for real.
            if (m.horizontalAdvance(line.toString()) <= width) { ++n; continue; }
            QTextLayout l(line.toString(), font);
            l.beginLayout();
            for (auto x = l.createLine(); x.isValid(); x = l.createLine()) { x.setLineWidth(width); ++n; }
            l.endLayout();
        }
        if ((most = qMax(most, n)) >= 7) return 7;
    }
    return most;
}

} // namespace amvon
