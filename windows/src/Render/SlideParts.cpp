#include "SlideParts.h"
#include "Core/DayTime.h"
#include "Core/MediaFiles.h"
#include <QCache>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QMutex>
#include <QPainter>
#include <QPointer>
#include <QThread>
#include <QThreadPool>
#include <atomic>

namespace amvon {

// MARK: Pieces
SlidePlan::SlidePlan(const ProSlide &s) : slide(s), builds(s)
{
    const auto size = s.size();
    canvas = {qMax(1.0, size.width), qMax(1.0, size.height)};
    if (s.drawsBackground()) background = s.background();
    followsClock = LiveValues::followsClock(s);
    using K = Part::Kind;
    for (const auto &e : s.elements()) {
        if (e.isHidden() || e.opacity() <= 0) continue;
        const bool scrolls = scroller(e).isEnabled && e.rtf(), live = e.raw.has(6), own = live || builds.has(e.id());
        isLive = isLive || live;
        ProElement body = e;
        if (scrolls) body.setRtf(std::nullopt);
        if (!scrolls || e.fillEnabled() || e.strokeEnabled()) {
            const QRectF r = region(body, canvas);
            if (!r.isEmpty()) {
                if (!own && !scrolls && !parts.isEmpty() && parts.last().kind == K::Still && parts.last().element.isEmpty()) { parts.last().elements.append(body); parts.last().region |= r; }
                else parts.append({live && !scrolls ? K::Live : K::Still, {body}, r, own || scrolls ? e.id() : QString()});
            }
        }
        if (scrolls) parts.append({K::Ticker, {e}, e.frame().rect(), e.id()});
    }
}
QRectF SlidePlan::region(const ProElement &e, const QSizeF &canvas)
{
    const auto p = e.frame();
    QRectF f(p.x, p.y, qMax(0.0, p.width), qMax(0.0, p.height));
    // A drawn outline may reach past its box, for example a mask with an opening.
    if (shape(e).kind == ProShape::Kind::Custom)
        for (const auto &q : e.path()) if (q.x < 0 || q.x > 1 || q.y < 0 || q.y > 1) {
            const QPointF at(p.x + q.x * p.width, p.y + q.y * p.height);
            f.setCoords(qMin(f.left(), at.x()), qMin(f.top(), at.y()), qMax(f.right(), at.x()), qMax(f.bottom(), at.y()));
        }
    if (e.textScaling() == ProElement::Scaling::Container) f.setHeight(qMax(f.height(), canvas.height() - f.top())); // the box grows with its text
    if (e.rotation() != 0) {
        const auto c = f.center();
        QTransform t;
        t.translate(c.x(), c.y()); t.rotate(e.rotation()); t.translate(-c.x(), -c.y());
        f = t.mapRect(f);
    }
    double margin = 24;
    if (e.strokeEnabled()) margin += e.strokeWidth();
    if (e.shadowEnabled()) { const auto s = e.shadow(); margin += s.offset + s.blur * 2; }
    if (e.textShadowEnabled()) { const auto s = e.textShadow(); margin += s.offset + s.blur * 2; }
    if (const auto s = feather(e); s.isEnabled) margin += s.radius * qMax(f.width(), f.height());
    if (const auto b = lineBackground(e); b.isEnabled) margin += 200 + qAbs(b.addedWidth) + qAbs(b.addedHeight) + qAbs(b.shiftX) + qAbs(b.shiftY);
    return f.adjusted(-margin, -margin, margin, margin) & QRectF({0, 0}, canvas);
}

// MARK: Drawing
namespace {
struct Cache {
    QMutex lock;
    QCache<QByteArray, QImage> all{160 * 1024}; // in KB
};
Cache &cache() { static Cache c; return c; }
}
void rendercache::clear() { QMutexLocker l(&cache().lock); cache().all.clear(); }

QRect PartJob::pixels() const
{
    const auto &r = part.region;
    const double e = 1e-6;
    const int x = int(std::floor(r.left() * scale + e)), y = int(std::floor(r.top() * scale + e));
    return QRect(x, y, int(std::ceil(r.right() * scale - e)) - x, int(std::ceil(r.bottom() * scale - e)) - y);
}
Picture PartJob::draw() const
{
    const QRect px = pixels();
    if (scale <= 0 || px.width() < 1 || px.height() < 1) return {};
    const QRectF frame(px.x() / scale, px.y() / scale, px.width() / scale, px.height() / scale);
    QCryptographicHash h(QCryptographicHash::Sha1);
    const auto number = [&](double v) { h.addData(QByteArrayView(reinterpret_cast<const char *>(&v), sizeof v)); };
    const auto color = [&](const std::optional<ProColor> &c) { if (c) { number(c->r); number(c->g); number(c->b); number(c->a); } else number(-1); };
    const auto words = [&](const QString &s) { number(double(s.size())); h.addData(QByteArrayView(reinterpret_cast<const char *>(s.utf16()), s.size() * 2)); };
    for (const auto &e : part.elements) { const auto d = e.raw.encoded(); number(double(d.size())); h.addData(d); }
    for (const double v : {double(px.x()), double(px.y()), double(px.width()), double(px.height()), scale, canvas.width(), canvas.height()}) number(v);
    // Live words are in the object's own style, all but the colour.
    if (live.text) { words(live.text->text); if (!live.text->runs.isEmpty()) color(live.text->runs.first().style.character.color); } else number(-2);
    color(live.fill); color(ground);
    if (live.slide) h.addData(live.slide->raw.encoded());
    if (!files.isEmpty()) { auto keys = files.keys(); std::sort(keys.begin(), keys.end()); for (const auto &k : std::as_const(keys)) { words(k.toString()); words(files[k]); } }
    const QByteArray key = h.result();
    { QMutexLocker l(&cache().lock); if (const auto *i = cache().all.object(key)) return {*i, frame}; }

    SlideRenderer r;
    r.drawsBackground = false;
    if (live.text) { const QString id = part.element; r.liveText = [id, t = *live.text](const ProElement &e) { return e.id() == id ? std::optional(t) : std::nullopt; }; }
    r.image = [this](const ProMedia &m) { const auto u = m.url(); return u ? ImageCache::shared().image(files.contains(*u) ? files[*u] : files::standard(u->toLocalFile()), mediafiles::start(m)) : QImage(); };
    QImage image(px.size(), QImage::Format_ARGB32_Premultiplied);
    image.fill(ground ? ground->color() : QColor(Qt::transparent));
    {
        QPainter p(&image);
        p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
        p.translate(-px.x(), -px.y());
        p.save();
        p.scale(scale, scale);
        p.setClipRect(QRectF({0, 0}, canvas));
        for (auto e : part.elements) {
            if (live.fill) { const auto own = e.fillColor(); e.setFillColor(ProColor(live.fill->r, live.fill->g, live.fill->b, own ? own->a : live.fill->a)); }
            r.draw(e, &p, canvas);
        }
        p.restore();
        if (live.slide && !part.elements.isEmpty()) { // a slide inside a slide
            const auto f = part.elements.first().frame();
            const auto s = live.slide->size();
            const double k = qMin(f.width / qMax(s.width, 1.0), f.height / qMax(s.height, 1.0)) * scale;
            const QSizeF own(s.width * k, s.height * k);
            p.translate(f.x * scale + (f.width * scale - own.width()) / 2, f.y * scale + (f.height * scale - own.height()) / 2);
            p.setClipRect(QRectF({0, 0}, own));
            r.draw(*live.slide, &p, own);
        }
    }
    QMutexLocker l(&cache().lock);
    cache().all.insert(key, new QImage(image), qMax<qsizetype>(1, image.sizeInBytes() / 1024));
    return {image, frame};
}

// MARK: Statistics
namespace {
struct Numbers {
    QMutex lock;
    QList<double> draws, blocks;
    void add(QList<double> &l, double v) { QMutexLocker g(&lock); l.append(v); if (l.size() > 240) l.remove(0, 120); }
};
Numbers &numbers() { static Numbers n; return n; }
}
void RenderStatistics::drew(double s) { numbers().add(numbers().draws, s); }
void RenderStatistics::blocked(double s) { numbers().add(numbers().blocks, s); }
void RenderStatistics::reset() { QMutexLocker g(&numbers().lock); numbers().draws.clear(); numbers().blocks.clear(); }
RenderStatistics::Summary RenderStatistics::summary()
{
    QMutexLocker g(&numbers().lock);
    const auto &n = numbers();
    const auto most = [](const QList<double> &l) { double m = 0; for (const double v : l) m = qMax(m, v); return m * 1000; };
    return {n.draws.isEmpty() ? 0 : n.draws.last() * 1000, most(n.draws), most(n.blocks), int(n.draws.size())};
}
RenderStatistics::Main::Main() : begin(steadySeconds()) {}
RenderStatistics::Main::~Main() { blocked(steadySeconds() - begin); }

// MARK: Threads
namespace renderqueue {
static QThreadPool *pool()
{
    static QThreadPool *p = [] {
        auto *q = new QThreadPool(qApp);
        q->setObjectName(QStringLiteral("amvon.render"));
        q->setMaxThreadCount(qMax(2, QThread::idealThreadCount() - 1));
        q->setThreadPriority(QThread::HighPriority);
        return q;
    }();
    return p;
}
static Picture timed(const std::function<Picture()> &job)
{
    const double t = steadySeconds();
    const auto p = job();
    RenderStatistics::drew(steadySeconds() - t);
    return p;
}
void run(const QList<std::function<Picture()>> &jobs, bool now, QObject *owner, std::function<void(const QList<Picture> &)> done)
{
    if (now || jobs.isEmpty()) {
        QList<Picture> out;
        for (const auto &j : jobs) out.append(timed(j));
        done(out);
        return;
    }
    struct Shared { QList<Picture> out; std::atomic<int> left; std::function<void(const QList<Picture> &)> done; };
    auto s = std::make_shared<Shared>();
    s->out.resize(jobs.size());
    s->left = int(jobs.size());
    s->done = std::move(done);
    auto *slots_ = s->out.data();
    // Whether the owner still lives is only asked on its own thread.
    const QPointer<QObject> who(owner);
    for (qsizetype i = 0; i < jobs.size(); ++i)
        pool()->start([s, slots_, i, job = jobs[i], who] {
            slots_[i] = timed(job);
            if (--s->left == 0) QMetaObject::invokeMethod(qApp, [s, who] { if (who) s->done(s->out); }, Qt::QueuedConnection);
        });
}
void run(const QList<PartJob> &jobs, bool now, QObject *owner, std::function<void(const QList<Picture> &)> done)
{
    QList<std::function<Picture()>> l;
    for (const auto &j : jobs) l.append([j] { return j.draw(); });
    run(l, now, owner, std::move(done));
}
void later(std::function<void()> work)
{
    static QThreadPool *p = [] { auto *q = new QThreadPool(qApp); q->setMaxThreadCount(1); q->setThreadPriority(QThread::LowPriority); return q; }();
    p->start(std::move(work));
}
}

// MARK: Themes
ThemeSource *ThemeSource::shared() { static auto *s = [] { auto *t = new ThemeSource; t->setParent(qApp); return t; }(); return s; }
ThemeSource::ThemeSource()
{
    const auto look = [this] { emit changed(); };
    connect(&watcher, &QFileSystemWatcher::directoryChanged, this, look);
    connect(&watcher, &QFileSystemWatcher::fileChanged, this, look);
}
std::optional<ProSlide> ThemeSource::slide(const std::optional<ThemeReference> &r, const Workspace &ws)
{
    if (!r) return std::nullopt;
    const QString path = ws.themesPath() + u'/' + r->theme + QStringLiteral("/Theme");
    const QFileInfo info(path);
    const qint64 stamp = info.exists() ? info.lastModified().toMSecsSinceEpoch() * 31 + info.size() : -1;
    auto i = themes.find(path);
    if (i == themes.end() || i->stamp != stamp) {
        i = themes.insert(path, {stamp, ws.theme(r->theme)});
        // A file that is replaced as a whole is forgotten by the watcher; its folder tells about the new one.
        if (stamp >= 0) { if (!watcher.files().contains(path)) watcher.addPath(path); if (const QString d = info.absolutePath(); !watcher.directories().contains(d)) watcher.addPath(d); }
    }
    if (!i->theme) return std::nullopt;
    for (const auto &s : i->theme->slides) if (sameID(s.id(), r->slideID)) return s.slide();
    return std::nullopt;
}
ProSlide ThemeSource::apply(const std::optional<ProSlide> &screen, const ProSlide &slide, bool fits, const std::optional<ProSlide> &look)
{
    const bool isLook = fits && look;
    const auto &theme = isLook ? look : screen;
    if (!theme) return slide;
    struct Pair { ProSlide slide, theme; bool fits = false, isLook = false; ProSlide result; };
    static QMutex lock;
    static QList<Pair> known;
    const auto find = [&]() -> const Pair * { for (auto i = known.crbegin(); i != known.crend(); ++i) if (i->fits == fits && i->isLook == isLook && i->slide == slide && i->theme == *theme) return &*i; return nullptr; };
    { QMutexLocker l(&lock); if (const auto *p = find()) return p->result; }
    ProSlide r = isLook ? theming::scripture(*theme, slide) : fits ? theming::fit(theme, slide) : theming::apply(theme, slide);
    // The style changes how a slide looks, not how many clicks it takes: its own builds stay.
    auto all = r.elements();
    const auto own = slide.elements();
    bool differs = false;
    for (auto &e : all)
        for (const auto &o : own) if (o.id() == e.id()) {
            for (const int n : {2, 3}) if (e.raw.values(n) != o.raw.values(n)) { const auto v = o.raw.values(n); e.raw.set(n, v.isEmpty() ? std::nullopt : std::optional(v.last())); differs = true; }
            break;
        }
    if (differs) r.setElements(all);
    QMutexLocker l(&lock);
    if (!find()) known.append({slide, *theme, fits, isLook, r});
    if (known.size() > 24) known.remove(0, 8);
    return r;
}
std::optional<ProSlide> ThemeSource::decode(const QByteArray &d)
{
    static QMutex lock;
    static QHash<QByteArray, ProSlide> known;
    { QMutexLocker l(&lock); if (const auto i = known.constFind(d); i != known.constEnd()) return *i; }
    const auto s = ProSlide::parse(d);
    if (!s) return std::nullopt;
    QMutexLocker l(&lock);
    if (known.size() > 64) known.clear();
    known.insert(d, *s);
    return s;
}

} // namespace amvon
