#include "Api.h"
#include "Core/Words.h"
#include "Render/LiveValues.h"
#include "Render/RichText.h"
#include "Render/SlideRenderer.h"
#include <QBuffer>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPainter>
#include <algorithm>
#include <cmath>

namespace amvon {

namespace {

ActionError notFound() { return {404, QStringLiteral("Not found")}; }
QByteArray compact(const QJsonObject &o) { return QJsonDocument(o).toJson(QJsonDocument::Compact); }
QJsonValue hex(const std::optional<ProColor> &c)
{
    if (!c) return QJsonValue();
    const auto part = [](double v) { return QStringLiteral("%1").arg(int(std::lround(qBound(0.0, v, 1.0) * 255)), 2, 16, QLatin1Char('0')); };
    return QString(u'#' + part(c->r) + part(c->g) + part(c->b));
}
QString nameOf(const QString &path)
{
    const auto file = path.section(u'/', -1);
    const auto dot = file.lastIndexOf(u'.');
    return dot > 0 ? file.left(dot) : file;
}
QJsonObject refusal(QJsonObject reply, int status, const QString &message)
{
    reply.insert(QStringLiteral("ok"), false);
    reply.insert(QStringLiteral("status"), status);
    reply.insert(QStringLiteral("error"), message);
    return reply;
}

} // namespace

// MARK: Pictures

WebThumbnails::WebThumbnails()
{
    pool.setMaxThreadCount(2);
    pool.setThreadPriority(QThread::LowPriority);
}
WebThumbnails::~WebThumbnails() { pool.clear(); pool.waitForDone(); }

QString WebThumbnails::version(const ProCue &cue, const ProSlide &slide)
{
    // FNV-1a: the same number after a restart and on every system.
    quint64 h = 0xcbf29ce484222325ull;
    const auto add = [&h](const QByteArray &d) { for (const char c : d) h = (h ^ quint8(c)) * 0x100000001b3ull; };
    add(slide.raw.encoded());
    for (const auto &a : cue.actions()) if (a.isEnabled()) if (const auto m = a.media()) if (const auto u = m->url()) add(u->toEncoded());
    return QString::number(h, 36);
}
void WebThumbnails::jpeg(const ProSlide &slide, const std::optional<MediaItem> &background, int width, const QHash<QUrl, QString> &files, const QString &key, std::function<void(const QByteArray &)> done)
{
    {
        const QMutexLocker l(&lock);
        if (const auto *hit = kept.object(key)) { const auto d = *hit; return done(d); }
    }
    pool.start([this, slide, background, width, files, key, done = std::move(done)] {
        const auto d = draw(slide, background, width, files);
        if (!d.isEmpty()) { const QMutexLocker l(&lock); kept.insert(key, new QByteArray(d), std::max<qsizetype>(1, d.size() >> 10)); }
        done(d);
    });
}
QByteArray WebThumbnails::draw(const ProSlide &slide, const std::optional<MediaItem> &background, int width, const QHash<QUrl, QString> &files)
{
    const auto size = slide.size();
    const QSize pixels(width, std::max(1, int(std::lround(width * size.height / std::max(1.0, size.width)))));
    QImage out(pixels, QImage::Format_RGB32);
    out.fill(Qt::black);
    {
        QPainter p(&out);
        p.setRenderHints(QPainter::SmoothPixmapTransform | QPainter::Antialiasing);
        if (background) {
            const QImage i = ImageCache::shared().image(background->path, background->inPoint);
            if (!i.isNull()) {
                const double k = std::max(double(pixels.width()) / i.width(), double(pixels.height()) / i.height()), w = i.width() * k, h = i.height() * k;
                p.drawImage(QRectF((pixels.width() - w) / 2, (pixels.height() - h) / 2, w, h), i);
            }
        }
        SlideRenderer r;
        r.image = [&files](const ProMedia &m) { return ImageCache::shared().image(m, files); };
        p.drawImage(0, 0, r.draw(slide, pixels));
    }
    QByteArray d;
    QBuffer b(&d);
    b.open(QIODevice::WriteOnly);
    return out.save(&b, "JPG", 80) ? d : QByteArray();
}

// MARK: Updates

RemoteApi::RemoteApi(AppContext *c, QObject *parent) : QObject(parent), catalog(c), actions(c, &catalog), context(c)
{
    // At most ten updates a second, however fast things change.
    soon.setSingleShot(true);
    soon.setInterval(100);
    connect(&soon, &QTimer::timeout, this, &RemoteApi::refresh);
    // Positions move without LiveState changing.
    moving.setInterval(500);
    connect(&moving, &QTimer::timeout, this, &RemoteApi::refresh);

    auto *l = c->live();
    for (const auto signal : {&LiveState::settled, &LiveState::timersTicked, &LiveState::remainingChanged, &LiveState::timecodeChanged}) connect(l, signal, this, &RemoteApi::schedule);
    connect(c->documents(), &DocumentStore::currentChanged, this, &RemoteApi::schedule);
    auto *ws = c->workspace();
    const auto lists = [this] { ++revision; schedule(); };
    for (StoreBase *s : std::initializer_list<StoreBase *>{&ws->playlists, &ws->timers, &ws->props, &ws->macros, &ws->looks, &ws->stageLayouts, &ws->media}) connect(s, &StoreBase::changed, this, lists);
    connect(ws, &Workspace::librariesChanged, this, lists);
}
void RemoteApi::setWatched(bool v)
{
    if (v == watched) return;
    watched = v;
    if (!v) { soon.stop(); moving.stop(); return; }
    last.clear();
    ++revision;
    refresh();
}
void RemoteApi::schedule() { if (watched && !soon.isActive()) soon.start(); }
void RemoteApi::refresh()
{
    if (!watched) return;
    send("live", live());
    send("clock", clock());
    send("lists", {{QStringLiteral("revision"), revision}});
    const auto plays = [&](OutputLayer l) { const auto s = context->playback ? context->playback->playback(l) : std::nullopt; return s && s->isPlaying; };
    if (!plays(OutputLayer::Media) && !plays(OutputLayer::Audio)) moving.stop();
    else if (!moving.isActive()) moving.start();
}
void RemoteApi::send(const char *topic, const QJsonObject &value)
{
    const auto d = compact({{QStringLiteral("topic"), QString::fromLatin1(topic)}, {QStringLiteral("data"), value}});
    auto &before = last[topic];
    if (before == d) return;
    before = d;
    if (publish) publish(topic, d);
}

// MARK: Requests

void RemoteApi::handle(const HttpRequest &r, const PairedDevice &device, NetworkServer::Answer done)
{
    try {
        const auto s = r.segments();
        if (r.method != QStringLiteral("POST") && s.size() == 7 && s[0] == QStringLiteral("api") && s[1] == QStringLiteral("v1") && s[2] == QStringLiteral("presentations") && s[4] == QStringLiteral("slides") && s[6] == QStringLiteral("thumbnail"))
            thumbnail(catalog.document(s[3]), s[5], r, done);
        else done(answer(r, device));
    } catch (const ActionError &e) { done(HttpResponse::error(e.status, e.message)); }
}
HttpResponse RemoteApi::answer(const HttpRequest &r, const PairedDevice &device)
{
    const auto s = r.segments();
    if (s.size() < 3 || s[0] != QStringLiteral("api") || s[1] != QStringLiteral("v1")) throw notFound();
    const auto is = [&](const char *what, int count) { return s.size() == count && s[2] == QLatin1StringView(what); };
    const bool isPost = r.method == QStringLiteral("POST");
    if (is("command", 3)) {
        if (!isPost) throw ActionError{405, QStringLiteral("Use POST")};
        if (device.role != Role::Control) throw ActionError{403, QStringLiteral("This device can only watch")};
        const auto o = QJsonDocument::fromJson(r.body);
        if (!o.isObject()) throw ActionError{400, QStringLiteral("This is not a JSON object")};
        actions.run(o.object());
        return HttpResponse::json({{QStringLiteral("ok"), true}});
    }
    if (isPost) throw ActionError{405, QStringLiteral("Use GET")};
    auto *ws = context->workspace();
    if (is("status", 3))
        return HttpResponse::json({{QStringLiteral("app"), QStringLiteral("Amvon")}, {QStringLiteral("api"), 1}, {QStringLiteral("role"), json::name(device.role)}, {QStringLiteral("live"), live()}, {QStringLiteral("clock"), clock()}, {QStringLiteral("revision"), revision}});
    if (is("libraries", 3)) {
        QJsonArray a;
        for (const auto &l : ws->libraries()) a.append(QJsonObject{{QStringLiteral("id"), Catalog::id(l.path)}, {QStringLiteral("name"), l.name}, {QStringLiteral("count"), qint64(catalog.presentations(l).size())}});
        return HttpResponse::json({{QStringLiteral("libraries"), a}});
    }
    if (is("libraries", 4)) {
        const auto *l = catalog.library(s[3]);
        if (!l) throw ActionError{404, QStringLiteral("There is no such library")};
        const SearchText wanted(r.query.value(QStringLiteral("search")));
        QJsonArray a;
        for (const auto &p : catalog.presentations(*l)) if (const QString n = nameOf(p); wanted.matches(n)) a.append(QJsonObject{{QStringLiteral("id"), Catalog::id(p)}, {QStringLiteral("name"), n}});
        return HttpResponse::json({{QStringLiteral("id"), s[3]}, {QStringLiteral("name"), l->name}, {QStringLiteral("presentations"), a}});
    }
    if (is("playlists", 3)) {
        QJsonArray a;
        for (const auto &p : ws->playlists.items()) a.append(playlist(p));
        return HttpResponse::json({{QStringLiteral("playlists"), a}});
    }
    if (is("playlists", 4)) {
        for (const auto &p : ws->playlists.items()) if (amvon::text(p.id).compare(s[3], Qt::CaseInsensitive) == 0) return HttpResponse::json(playlist(p));
        throw ActionError{404, QStringLiteral("There is no such playlist")};
    }
    if (is("presentations", 4)) return HttpResponse::json(presentation(catalog.document(s[3]), s[3]));
    if (is("controls", 3)) return HttpResponse::json(controls());
    throw notFound();
}
QByteArray RemoteApi::handleSocket(const QByteArray &words, const PairedDevice &device)
{
    QJsonObject reply{{QStringLiteral("topic"), QStringLiteral("reply")}};
    const auto d = QJsonDocument::fromJson(words);
    if (!d.isObject()) return compact(refusal(reply, 400, QStringLiteral("This is not a JSON object")));
    const auto o = d.object();
    const auto request = o.value(QStringLiteral("request"));
    if (request.isString()) reply.insert(QStringLiteral("request"), request.toString().left(64));
    else if (request.isDouble() && request.toDouble() == std::floor(request.toDouble())) reply.insert(QStringLiteral("request"), request);
    if (device.role != Role::Control) return compact(refusal(reply, 403, QStringLiteral("This device can only watch")));
    try {
        actions.run(o);
        reply.insert(QStringLiteral("ok"), true);
        return compact(reply);
    } catch (const ActionError &e) { return compact(refusal(reply, e.status, e.message)); }
}

// MARK: State

QString RemoteApi::text(const ProSlide &s)
{
    // Text boxes are stored back to front; people read them top to bottom.
    QList<std::pair<double, QString>> lines;
    for (const auto &e : s.elements()) {
        if (e.isHidden() || e.opacity() <= 0) continue;
        const QString t = RichText::plain(e).replace(QChar(0x2028), u'\n').trimmed();
        if (!t.isEmpty()) lines.append({e.frame().y, t});
    }
    std::stable_sort(lines.begin(), lines.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    QStringList r;
    for (const auto &l : lines) r.append(l.second);
    return r.join(u'\n');
}
QJsonObject RemoteApi::live()
{
    auto *l = context->live();
    const auto orNull = [](const std::optional<QString> &s) { return s ? QJsonValue(*s) : QJsonValue(); };
    const auto shown = [&](const std::optional<LiveSlide> &s) -> QJsonValue {
        if (!s) return QJsonValue();
        return QJsonObject{{QStringLiteral("presentation"), orNull(catalog.idOf(s->document))}, {QStringLiteral("name"), nameOf(s->document)}, {QStringLiteral("slide"), s->cueID}, {QStringLiteral("position"), s->index}, {QStringLiteral("total"), s->total},
                           {QStringLiteral("group"), s->groupName}, {QStringLiteral("text"), text(s->slide)}, {QStringLiteral("nextText"), s->next ? text(*s->next) : QString()}, {QStringLiteral("notes"), RichText::parse(s->slide.notesRTF().value_or(QByteArray())).text}};
    };
    const auto item = [](const std::optional<LiveMedia> &m) -> QJsonValue {
        if (!m) return QJsonValue();
        return QJsonObject{{QStringLiteral("id"), amvon::text(m->item.id)}, {QStringLiteral("name"), m->item.name}, {QStringLiteral("kind"), json::name(m->item.kind)}};
    };
    QJsonObject layers;
    for (const auto x : allLayers) if (x != OutputLayer::Mask) layers.insert(RemoteActions::name(x), l->isActive(x));
    QJsonArray props;
    for (const auto &p : l->props()) props.append(amvon::text(p));
    auto *current = context->documents()->current();
    return {{QStringLiteral("slide"), shown(l->slide())}, {QStringLiteral("announcement"), shown(l->announcement())}, {QStringLiteral("media"), item(l->media())}, {QStringLiteral("audio"), item(l->audio())},
            {QStringLiteral("layers"), layers}, {QStringLiteral("look"), l->look().isNull() ? QJsonValue() : QJsonValue(amvon::text(l->look()))}, {QStringLiteral("timer"), l->shownTimer() ? QJsonValue(amvon::text(l->shownTimer()->id)) : QJsonValue()},
            {QStringLiteral("props"), props}, {QStringLiteral("audienceOn"), l->audienceEnabled()}, {QStringLiteral("stageOn"), l->stageEnabled()}, {QStringLiteral("recording"), l->isRecording()},
            {QStringLiteral("current"), current ? orNull(catalog.idOf(current->path())) : QJsonValue()}};
}
QJsonObject RemoteApi::clock() const
{
    auto *l = context->live();
    const auto transport = [&](OutputLayer layer) -> QJsonValue {
        const auto p = context->playback ? context->playback->playback(layer) : std::nullopt;
        if (!p) return QJsonValue();
        return QJsonObject{{QStringLiteral("position"), std::round(p->position * 10) / 10}, {QStringLiteral("duration"), p->duration ? QJsonValue(*p->duration) : QJsonValue()}, {QStringLiteral("playing"), p->isPlaying}};
    };
    const auto seconds = [](const std::optional<double> &d) { return d ? QJsonValue(std::ceil(*d)) : QJsonValue(); };
    QJsonObject timers, colors;
    for (const auto &t : context->workspace()->timers.items()) timers.insert(amvon::text(t.id), l->timerText().value(t.id));
    for (auto i = l->timerColor().begin(); i != l->timerColor().end(); ++i) colors.insert(amvon::text(i.key()), hex(i.value()));
    return {{QStringLiteral("timers"), timers}, {QStringLiteral("timerColors"), colors}, {QStringLiteral("videoRemaining"), seconds(l->videoRemaining())}, {QStringLiteral("audioRemaining"), seconds(l->audioRemaining())},
            {QStringLiteral("timecode"), l->timecode()}, {QStringLiteral("media"), transport(OutputLayer::Media)}, {QStringLiteral("audio"), transport(OutputLayer::Audio)}};
}
QJsonObject RemoteApi::playlist(const Playlist &p)
{
    using K = PlaylistItem::Content::Kind;
    QJsonArray items;
    for (const auto &i : p.items) {
        QJsonObject o{{QStringLiteral("id"), amvon::text(i.id)}, {QStringLiteral("name"), i.name}};
        switch (i.content.kind) {
        case K::Header: o.insert(QStringLiteral("kind"), QStringLiteral("header")); o.insert(QStringLiteral("color"), hex(i.content.color)); break;
        case K::Presentation: {
            const auto id = catalog.idOf(i.content.path);
            o.insert(QStringLiteral("kind"), QStringLiteral("presentation"));
            o.insert(QStringLiteral("presentation"), id ? QJsonValue(*id) : QJsonValue());
            break;
        }
        case K::Media: o.insert(QStringLiteral("kind"), QStringLiteral("media")); break;
        case K::Placeholder: o.insert(QStringLiteral("kind"), QStringLiteral("placeholder")); break;
        }
        items.append(o);
    }
    return {{QStringLiteral("id"), amvon::text(p.id)}, {QStringLiteral("name"), p.name}, {QStringLiteral("folder"), p.folder ? QJsonValue(*p.folder) : QJsonValue()}, {QStringLiteral("items"), items}};
}
QJsonObject RemoteApi::presentation(PresentationDocument *d, const QString &id) const
{
    QJsonArray slides;
    std::optional<ProSize> size;
    const auto steps = d->sequence();
    for (qsizetype i = 0; i < steps.size(); ++i) {
        const auto &[group, cue] = steps[i];
        const auto slide = cue.slide();
        const auto actions = cue.actions();
        slides.append(QJsonObject{{QStringLiteral("slide"), cue.id()}, {QStringLiteral("position"), qint64(i)}, {QStringLiteral("label"), cue.name()}, {QStringLiteral("group"), group.name()}, {QStringLiteral("color"), hex(group.color())},
                                  {QStringLiteral("text"), slide ? text(*slide) : QString()}, {QStringLiteral("enabled"), cue.isEnabled()}, {QStringLiteral("version"), slide ? WebThumbnails::version(cue, *slide) : QString()},
                                  {QStringLiteral("media"), std::any_of(actions.begin(), actions.end(), [](const auto &a) { return a.isEnabled() && a.media().has_value(); })}});
    }
    for (const auto &c : d->content().cues) if (const auto s = c.slide()) { size = s->size(); break; }
    const ProSize z = size.value_or(ProSize{1920, 1080});
    return {{QStringLiteral("id"), id}, {QStringLiteral("name"), d->name()}, {QStringLiteral("width"), z.width}, {QStringLiteral("height"), z.height}, {QStringLiteral("announcement"), d->isAnnouncement()}, {QStringLiteral("slides"), slides}};
}
QJsonObject RemoteApi::controls() const
{
    auto *ws = context->workspace();
    const auto plain = [](const auto &items) { QJsonArray a; for (const auto &x : items) a.append(QJsonObject{{QStringLiteral("id"), amvon::text(x.id)}, {QStringLiteral("name"), x.name}}); return a; };
    QJsonArray props, macros, media;
    for (const auto &p : ws->props.items()) props.append(QJsonObject{{QStringLiteral("id"), amvon::text(p.id)}, {QStringLiteral("name"), p.name}, {QStringLiteral("collection"), p.collection}});
    for (const auto &m : ws->macros.items()) macros.append(QJsonObject{{QStringLiteral("id"), m.id}, {QStringLiteral("name"), m.name}, {QStringLiteral("collection"), m.collection}, {QStringLiteral("color"), hex(m.color)}});
    for (const auto &p : ws->media.items()) {
        QJsonArray items;
        for (const auto &i : p.items) items.append(QJsonObject{{QStringLiteral("id"), amvon::text(i.id)}, {QStringLiteral("name"), i.name}, {QStringLiteral("kind"), json::name(i.kind)}});
        media.append(QJsonObject{{QStringLiteral("id"), amvon::text(p.id)}, {QStringLiteral("name"), p.name}, {QStringLiteral("audio"), p.isAudio}, {QStringLiteral("items"), items}});
    }
    return {{QStringLiteral("timers"), plain(ws->timers.items())}, {QStringLiteral("props"), props}, {QStringLiteral("macros"), macros}, {QStringLiteral("looks"), plain(ws->looks.items())},
            {QStringLiteral("stageLayouts"), plain(ws->stageLayouts.items())}, {QStringLiteral("media"), media}};
}
void RemoteApi::thumbnail(PresentationDocument *d, const QString &id, const HttpRequest &r, NetworkServer::Answer done)
{
    const auto *cue = d->content().cue(id);
    const auto slide = cue ? cue->slide() : std::nullopt;
    if (!slide) throw ActionError{404, QStringLiteral("There is no such slide")};
    bool ok = false;
    const int asked = r.query.value(QStringLiteral("width")).toInt(&ok), width = ok ? qBound(80, asked, 1280) : 320;
    const QByteArray tag = '"' + WebThumbnails::version(*cue, *slide).toLatin1() + '-' + QByteArray::number(width) + '"';
    HttpResponse x;
    x.with("ETag", tag).with("Cache-Control", "private, max-age=86400");
    if (r.header("if-none-match") == tag) { x.status = 304; return done(x); }
    std::optional<MediaItem> background;
    for (const auto &a : cue->actions()) {
        const auto m = a.isEnabled() ? a.media() : std::nullopt;
        const auto item = m ? context->mediaItem(*m) : std::nullopt;
        if (item && (item->kind == MediaItem::Kind::Image || item->kind == MediaItem::Kind::Video)) { background = item; break; }
    }
    thumbnails.jpeg(LiveValues(context).withTimers(*slide), background, width, context->files(slide->elements()), QString::fromLatin1(tag), [x, done](const QByteArray &jpeg) mutable {
        if (jpeg.isEmpty()) return done(HttpResponse::error(503, QStringLiteral("The picture could not be drawn")));
        x.with("Content-Type", "image/jpeg");
        x.body = jpeg;
        done(x);
    });
}

} // namespace amvon
