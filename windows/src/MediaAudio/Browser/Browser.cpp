#include "Browser.h"
#include <QClipboard>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QGuiApplication>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QRegularExpression>
#include <QUrlQuery>

namespace amvon {

using pagescript::Report;

namespace {
MediaItem ownItem() { auto i = MediaEngine::browserItem(); i.scaling = MediaScaling::Stretch; return i; }
constexpr QSize stage{1920, 1080};
}

Browser::Browser(MediaEngine *e) : picture(SurfaceFeed::make(ownItem())), engine(e)
{
    picture->opaque = true;
    film_->own = picture;
    settle.setSingleShot(true); settle.setInterval(40);
    connect(&settle, &QTimer::timeout, this, &Browser::place);
    connect(e->context->live(), &LiveState::videoInputChanged, this, [this] { if (air_ == Air::On && engine->context->live()->videoInput() != std::optional(MediaEngine::browserID)) leave(); });
}
Browser::~Browser() { finish(); }
void Browser::finish()
{
    ++turn;
    { std::lock_guard l(film_->m); film_->own.reset(); film_->air.reset(); film_->last = {}; }
    if (question) answer(false);
    answers.clear();
    page_.reset();
}

// MARK: The page

/// The web engine starts with the first page, not with the app.
bool Browser::wake()
{
    if (page_) return true;
    WebPage::Options o;
    o.isSilent = o.allowsFiles = engine->isSilent();
    // Sign-ins and cookies stay between launches of the app itself. Checks and tests leave nothing behind.
    if (o.isSilent) { if (!passing) passing = std::make_unique<QTemporaryDir>(); o.folder = passing->path(); }
    else o.folder = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/Browser");
    QDir().mkpath(o.folder);
    o.script = pagescript::source();
    page_ = WebPage::make(o);
    if (missing != !page_) { missing = !page_; emit changed(); }
    if (!page_) return false;
    connectPage();
    page_->resize(size_, scale);
    page_->zoom(zoom_);
    resting = false;
    applySound();
    return true;
}
void Browser::connectPage()
{
    auto *p = page_.get();
    connect(p, &WebPage::drawn, p, [f = film_](const QVideoFrame &v) {
        std::shared_ptr<SurfaceFeed> own, air;
        bool isNew;
        { std::lock_guard l(f->m); own = f->own; air = f->air; isNew = f->last.size() != v.size(); f->last = v; ++f->count; }
        for (const auto &x : {own, air}) {
            if (!x) continue;
            if (isNew) QMetaObject::invokeMethod(x.get(), [w = std::weak_ptr(x), s = v.size()] { if (const auto x = w.lock()) x->setSize(s); }, Qt::QueuedConnection);
            x->push(0, v);
        }
    }, Qt::DirectConnection);
    connect(p, &WebPage::addressChanged, this, [this](const QUrl &u) { if (u == address_) return; address_ = u; emit addressChanged(); });
    connect(p, &WebPage::titleChanged, this, [this](const QString &t) { title_ = t; report(); });
    connect(p, &WebPage::loadingChanged, this, [this](bool on) { if (on == loading) return; loading = on; if (on) progress_ = 0; emit loadingChanged(); });
    connect(p, &WebPage::progressChanged, this, [this](double v) { progress_ = v; emit loadingChanged(); });
    connect(p, &WebPage::historyChanged, this, [this](bool b, bool f) { back_ = b; forward_ = f; emit changed(); });
    connect(p, &WebPage::begun, this, &Browser::begun);
    connect(p, &WebPage::failed, this, [this](const QUrl &u, const QString &why) { if (!open_) return; if (!u.isEmpty() && u != address_) { address_ = u; emit addressChanged(); } problem_ = why; emit changed(); });
    connect(p, &WebPage::told, this, &Browser::told);
    connect(p, &WebPage::fileOffered, this, [this] { engine->post(QStringLiteral("Files are not saved here. Open the page in your own browser to download it."), false, QStringLiteral("Open there"), [this] { openOutside(); }); });
    connect(p, &WebPage::asked, this, [this](const WebPage::Question &q) {
        if (question) answer(false);
        // While people see the video alone, nobody sees the page. It gets no answer, but it must not wait for one.
        if (!isSeen()) { q.answer(false, {}); return; }
        question = q;
        emit questionChanged();
    });
    connect(p, &WebPage::cursorChanged, this, [this](const QCursor &c) { cursor_ = c; emit cursorChanged(); });
    connect(p, &WebPage::focused, this, [this] { hasKeys = true; });
    connect(p, &WebPage::crashed, this, [this](bool isOver) {
        reports.clear(); videoChanged();
        if (air_ != Air::Off) takeOff();
        if (!isOver) { page_->reload(); return; }
        page_.release()->deleteLater();
        loading = false; back_ = forward_ = false;
        if (open_) problem_ = QStringLiteral("The browser stopped by itself.");
        emit loadingChanged(); emit changed();
    });
    connect(p, &WebPage::broke, this, [this](const QString &why) {
        if (air_ != Air::Off) takeOff();
        page_.release()->deleteLater();
        loading = false; back_ = forward_ = false;
        if (open_) problem_ = why;
        emit loadingChanged(); emit changed();
    });
    p->onKey = [this](QKeyEvent &e) { return key(e) || passOn(e); };
}
QString Browser::shortAddress() const
{
    if (!open_ || address_.isEmpty() || address_.scheme() == u"about") return {};
    static const QRegularExpression start(QStringLiteral("^https?://(www\\.)?"));
    QString s = address_.toString();
    s.remove(start);
    return s.endsWith(u'/') ? s.chopped(1) : s;
}
bool Browser::go(const QString &typed)
{
    const auto u = web::url(engine->settings.value().webSearch, typed);
    if (!u) return false;
    open(*u);
    return true;
}
void Browser::open(const QUrl &u)
{
    problem_.clear();
    address_ = u;
    emit addressChanged();
    if (!std::exchange(open_, true)) emit isOpenChanged();
    emit changed();
    if (!wake()) return;
    page_->load(u);
    place();
}
void Browser::openHome(const QString &s) { open(web::home(json::named<WebSearch>(s).value_or(WebSearch::YouTube))); }
void Browser::back() { if (!page_) return; problem_.clear(); page_->back(); emit changed(); }
void Browser::forward() { if (!page_) return; problem_.clear(); page_->forward(); emit changed(); }
void Browser::reload()
{
    // A page that never came has nothing to load again, and the engine itself may be gone.
    if (!problem_.isEmpty() || !page_) { if (!address_.isEmpty()) open(address_); return; }
    page_->reload();
}
void Browser::stopLoading() { if (page_) page_->stop(); }
void Browser::close()
{
    if (air_ != Air::Off) takeOff();
    if (question) answer(false);
    const bool was = std::exchange(open_, false);
    problem_.clear(); reports.clear();
    videoChanged();
    if (page_) page_->load(QUrl(QStringLiteral("about:blank")));
    address_ = QUrl();
    emit addressChanged(); emit changed();
    if (was) emit isOpenChanged();
}
void Browser::zoom(int d) { zoom_ = d == 0 ? 1 : std::clamp(zoom_ * (d > 0 ? 1.15 : 1 / 1.15), 0.5, 3.0); if (page_ && !isOnStage()) page_->zoom(zoom_); }
void Browser::openOutside() { if (address_.scheme().startsWith(u"http")) QDesktopServices::openUrl(address_); }
void Browser::copyAddress() { if (!address_.isEmpty()) QGuiApplication::clipboard()->setText(addressText()); }
void Browser::forgetEverything()
{
    close();
    if (!wake()) return;
    page_->forget([self = QPointer(this)] { if (self) self->engine->post(QStringLiteral("Cookies, sign-ins and stored pages were removed."), false); });
}
void Browser::getEngine() { QDesktopServices::openUrl(QUrl(QStringLiteral("https://developer.microsoft.com/microsoft-edge/webview2/"))); }
QVariantMap Browser::questionMap() const
{
    if (!question) return {};
    using K = WebPage::Question::Kind;
    return {{QStringLiteral("title"), question->site.isEmpty() ? QStringLiteral("The page says") : QStringLiteral("“%1” says").arg(question->site)}, {QStringLiteral("words"), question->words.left(1000)}, {QStringLiteral("preset"), question->preset},
            {QStringLiteral("cancels"), question->kind != K::Tell}, {QStringLiteral("types"), question->kind == K::Type}};
}
void Browser::answer(bool ok, const QString &typed)
{
    if (!question) return;
    const auto q = std::move(*question);
    question.reset();
    if (q.answer) q.answer(ok, typed);
    emit questionChanged();
}

// MARK: Its video

/// The video that counts: the largest one that runs, in whichever frame it is.
std::optional<Report> Browser::main() const
{
    const auto i = std::max_element(reports.begin(), reports.end(), [](const Report &a, const Report &b) { return a.weight() < b.weight(); });
    return i == reports.end() ? std::nullopt : std::optional(*i);
}
/// While it is alone on the screen it stays the one, whatever else the page starts.
std::optional<Report> Browser::video() const { const auto i = reports.constFind(chosen); return i == reports.constEnd() ? main() : std::optional(*i); }
void Browser::told(const QJsonObject &o)
{
    const QString id = o.value(QStringLiteral("id")).toString();
    if (id.isEmpty()) return;
    if (const auto a = o.value(QStringLiteral("answer")); a.isDouble()) { if (const auto f = answers.take(a.toInt())) f(o.value(QStringLiteral("value"))); return; }
    if (const auto r = Report::read(o)) reports.insert(id, *r); else reports.remove(id);
    videoChanged();
}
void Browser::videoChanged()
{
    const auto v = open_ ? video() : std::nullopt;
    if (hasVideo_ != v.has_value()) { hasVideo_ = v.has_value(); emit changed(); }
    if (v && std::abs(volume_ - v->volume) > 0.001) { volume_ = v->volume; emit volumeChanged(); }
    report();
    if (air_ != Air::On || kind_ != Kind::Video) return;
    const auto on = [this] { return air_ == Air::On && kind_ == Kind::Video; };
    // The site removed it and shows nothing new: a black screen helps nobody.
    if (!v) later(7000, [this, on] { if (on() && !video()) takeOff(); });
    // Lists go on by themselves within a moment. What still stands then is over: the screen goes back to what was there before.
    else if (v->hasEnded && !v->isAd) later(1200, [this, on, id = v->id] { if (const auto n = video(); on() && n && n->id == id && n->hasEnded && !n->isAd) takeOff(); });
}
void Browser::call(const QString &name, const QJsonValue &value, const Answer &done)
{
    const auto v = video();
    const QString to = chosen.isEmpty() ? v ? v->id : QString() : chosen;
    if (!page_ || to.isEmpty()) { if (done) done({}); return; }
    const int t = ++tickets;
    if (done) {
        answers.insert(t, done);
        QTimer::singleShot(700, this, [this, t] { if (const auto f = answers.take(t)) f({}); });
    }
    page_->run(pagescript::call(to, name, value, t));
}
void Browser::callAll(const QString &name, const QJsonValue &value) { if (page_) page_->run(pagescript::call({}, name, value, 0)); }
void Browser::setVolume(double v) { v = std::clamp(v, 0.0, 1.0); volume_ = v; emit volumeChanged(); call(QStringLiteral("volume"), v); }
bool Browser::perform(const PlaybackAction &a)
{
    const auto v = video();
    if (!v || air_ == Air::Off || kind_ != Kind::Video) return false;
    const auto seek = [&](double t) { if (!std::isfinite(a.seconds) || v->duration <= 0) return false; call(QStringLiteral("seek"), std::clamp(t, 0.0, std::max(0.0, v->duration - 0.05))); return true; };
    switch (a.kind) {
    case PlaybackAction::Kind::Play: call(QStringLiteral("play")); break;
    case PlaybackAction::Kind::Pause: call(QStringLiteral("pause")); break;
    case PlaybackAction::Kind::Toggle: call(v->isPaused ? QStringLiteral("play") : QStringLiteral("pause")); break;
    case PlaybackAction::Kind::Seek: return seek(a.seconds);
    case PlaybackAction::Kind::Skip: return seek(v->position + a.seconds);
    }
    return true;
}
/// Tells the transport panel.
void Browser::report()
{
    TransportLane::State s;
    if (air_ == Air::On || air_ == Air::Starting) {
        auto i = MediaEngine::browserItem();
        if (!title_.isEmpty()) i.name = title_;
        i.playback = PlaybackMode::Stop;
        s.item = i;
        const auto v = kind_ == Kind::Video ? video() : std::nullopt;
        if (v && v->duration > 0) { s.duration = v->duration; s.end = v->duration; }
        s.phase = v && !v->isPaused ? MediaPlayback::Phase::Playing : MediaPlayback::Phase::Paused;
        if (v) s.position = v->position;
    } else if (!engine->web.isShown()) return;
    engine->web.set(s);
    engine->publish();
}

// MARK: On air

void Browser::setAir(Air a) { ++turn; if (a == air_) return; air_ = a; emit airChanged(); emit changed(); }
void Browser::setListens(bool on) { if (on == listens_) return; listens_ = on; applySound(); emit changed(); }
void Browser::setWantsPage(bool on) { if (on == wantsPage_) return; wantsPage_ = on; emit changed(); choiceChanged(); }
void Browser::show()
{
    if (air_ != Air::Off) return;
    if (!open_ || !problem_.isEmpty() || !page_) { engine->post(QStringLiteral("Open a page in the browser first.")); return; }
    if (const auto v = video(); v && v->isLocked) engine->post(QStringLiteral("This site protects its video against copying, so the picture may stay black on the screens."));
    kind_ = next();
    // A video that comes up later does not push the page aside while people read it.
    if (kind_ == Kind::Page && !wantsPage_) { wantsPage_ = true; emit changed(); }
    setAir(Air::Starting);
    report();
    // Its place among the inputs is there before it is on air, and lets go by itself when this comes to nothing.
    engine->hold(MediaEngine::browserID);
    const std::shared_ptr<void> held(nullptr, [e = QPointer(engine)](void *) { if (e) e->release(MediaEngine::browserID); });
    arrange([this, held] {
        film([this, held](bool ok) {
            if (!ok) { end(); engine->post(QStringLiteral("The page could not be shown.")); return; }
            setAir(Air::On);
            shownPage = address_;
            applySound();
            auto *live = engine->context->live();
            live->setSlide(std::nullopt); live->setVideoInput(MediaEngine::browserID);
            if (kind_ == Kind::Video) { pauseMusic(); call(QStringLiteral("start")); }
            report();
        });
    });
}
void Browser::takeOff()
{
    if (air_ == Air::Starting) end();
    else if (auto *live = engine->context->live(); live->videoInput() == std::optional(MediaEngine::browserID)) live->setVideoInput(std::nullopt);
}
void Browser::choiceChanged()
{
    if (air_ != Air::On || kind_ == next()) return;
    ++turn;
    setKind(next());
    arrange([this] { film([this](bool ok) { if (!ok) { takeOff(); engine->post(QStringLiteral("The page could not be shown any longer.")); return; } if (kind_ == Kind::Video) pauseMusic(); report(); }); });
}
/// The outputs let go of it. Picture and sound fade together, then the page is the operator's again.
void Browser::leave()
{
    setAir(Air::Leaving);
    report();
    const double d = std::max(0.1, engine->pictureFade());
    resumeMusic();
    callAll(QStringLiteral("hush"), d);
    later(int(d * 1000) + 300, [this] { end(); });
}
void Browser::end()
{
    { std::lock_guard l(film_->m); film_->air.reset(); }
    setAir(Air::Off);
    if (wantsPage_) { wantsPage_ = false; emit changed(); }
    applySound(); report();
    arrange({});
}
/// Video alone or not, and in the right size.
void Browser::arrange(Then done)
{
    if (air_ != Air::Off && kind_ == Kind::Video) { fill(30, std::move(done)); return; }
    if (!chosen.isEmpty()) { call(QStringLiteral("fill"), false); chosen.clear(); }
    place();
    if (done) done();
}
/// Sites start over right after they open now and then. The video is back in a moment.
void Browser::fill(int tries, Then done)
{
    if (!reports.contains(chosen)) { const auto m = main(); chosen = m ? m->id : QString(); }
    const auto ready = [this, done] { place(); if (done) done(); };
    const auto again = [this, tries, done, ready] {
        chosen.clear();
        if (tries > 1 && air_ == Air::Starting) { later(100, [this, tries, done] { fill(tries - 1, done); }); return; }
        setKind(Kind::Page);
        if (!wantsPage_) { wantsPage_ = true; emit changed(); }
        ready();
    };
    if (chosen.isEmpty()) return again();
    call(QStringLiteral("fill"), true, [this, n = turn, ready, again](const QJsonValue &v) { if (n != turn) return; if (v.toBool()) ready(); else again(); });
}
void Browser::begun(const QUrl &u)
{
    reports.clear(); chosen.clear(); answers.clear();
    if (!problem_.isEmpty()) { problem_.clear(); emit changed(); }
    videoChanged();
    if (air_ != Air::On || kind_ != Kind::Video) return;
    // The video on the screen is gone with its page. When the site only started the same page again, it is back in a moment.
    if (!isSame(u, shownPage)) { takeOff(); return; }
    const auto look = std::make_shared<std::function<void(int)>>();
    *look = [this, w = std::weak_ptr(look)](int tries) {
        const auto self = w.lock();
        if (!self || air_ != Air::On || kind_ != Kind::Video) return;
        if (tries <= 0) { if (chosen.isEmpty()) takeOff(); return; }
        const auto again = [this, self, tries] { chosen.clear(); later(100, [self, tries] { (*self)(tries - 1); }); };
        const auto m = main();
        if (!m) return again();
        chosen = m->id;
        call(QStringLiteral("fill"), true, [this, again, n = turn](const QJsonValue &v) { if (n != turn) return; if (v.toBool()) call(QStringLiteral("start")); else again(); });
    };
    (*look)(60);
}
bool Browser::isSame(const QUrl &a, const QUrl &b)
{
    const auto video = [](const QUrl &u) { return QUrlQuery(u).queryItemValue(QStringLiteral("v")); };
    return a.host() == b.host() && a.path() == b.path() && video(a) == video(b);
}

// MARK: Sound

/// Fades music out while a web video speaks, and lets it go on from there afterwards.
void Browser::pauseMusic()
{
    const auto s = engine->sound();
    if (!s || !s->isPlaying() || music) return;
    music = s;
    s->fade(std::nullopt, 0, 1);
    QTimer::singleShot(1000, this, [this, w = std::weak_ptr(s), n = s->fades()] {
        const auto s = w.lock();
        if (!s || s->fades() != n || s != engine->sound()) return;
        engine->perform({PlaybackAction::Kind::Pause}, OutputLayer::Audio);
        s->fade(std::nullopt, 1, 0);
    });
}
void Browser::resumeMusic()
{
    const auto s = std::exchange(music, nullptr);
    if (!s || s != engine->sound()) return;
    if (s->isPlaying()) { s->fade(std::nullopt, 1, 1); return; }
    s->fade(0.0, 1, 1);
    engine->perform({PlaybackAction::Kind::Play}, OutputLayer::Audio);
}
void Browser::applySound() { if (page_) page_->setMuted(engine->isSilent() || !(listens_ || air_ == Air::On || air_ == Air::Leaving)); }

// MARK: Where the page is

/// Checks and pictures for them are drawn without a window on the screen.
bool Browser::isSeen() const { return panel && panel->isSeen(engine->isSilent()) && !isOnStage(); }
void Browser::attach(PagePanel *p) { panel = p; settle.start(); if (enters) QMetaObject::invokeMethod(this, &Browser::enter, Qt::QueuedConnection); }
void Browser::detach(PagePanel *p) { if (panel != p) return; setKeys(false); panel = nullptr; settle.start(); }
void Browser::moved() { if (!settle.isActive()) settle.start(); }
/// A video on air plays in full size whatever the window is like, and a page goes on when the operator works elsewhere.
void Browser::place()
{
    settle.stop();
    if (!page_) return;
    const bool seen = isSeen();
    QSize s = size_;
    double k = scale;
    if (isOnStage()) { s = stage; k = 1; }
    else if (seen) { k = panel->ratio(); s = QSize(std::max(64, qRound(panel->width() * k)), std::max(64, qRound(panel->height() * k))); }
    if (s != size_ || !qFuzzyCompare(k, scale)) { size_ = s; scale = k; page_->resize(s, k); }
    page_->zoom(isOnStage() ? 1 : zoom_);
    if (seen) page_->place(panel->window(), (panel->mapToScene({}) * k).toPoint());
    else { if (hasKeys) setKeys(false); page_->place(nullptr, {}); }
    const bool rests = air_ == Air::Off && !seen;
    if (rests == resting) return;
    resting = rests;
    if (!rests) page_->setAwake(true);
    callAll(QStringLiteral("rest"), rests);
    if (rests) page_->setAwake(false);
}
/// Hands the picture to the outputs. True when the first one is there.
void Browser::film(std::function<void(bool)> done)
{
    { std::lock_guard l(film_->m); film_->air.reset(); }
    const auto look = std::make_shared<std::function<void(int)>>();
    *look = [this, done = std::move(done), w = std::weak_ptr(look)](int tries) {
        const auto s = engine->session(MediaEngine::browserID);
        const QSize to = size_;
        bool ok = false;
        if (s) {
            std::lock_guard l(film_->m);
            const QSize have = film_->last.isValid() ? film_->last.size() : QSize();
            if (std::abs(have.width() - to.width()) <= 2 && std::abs(have.height() - to.height()) <= 2 && !have.isEmpty()) { ok = true; film_->air = s->feed; s->feed->setSize(have); s->feed->push(0, film_->last); }
        }
        if (ok || tries <= 0 || !s) { done(ok); return; }
        later(20, [self = w.lock(), tries] { (*self)(tries - 1); });
    };
    // The page needs a moment to draw itself in its new size.
    later(180, [look] { (*look)(100); });
}

// MARK: Keys

void Browser::enter() { enters = !panel; if (panel) panel->forceActiveFocus(Qt::OtherFocusReason); }
void Browser::setKeys(bool on)
{
    if (!on && panel) panel->setFocus(false);
    if (!page_ || (on && hasKeys)) return;
    hasKeys = on;
    page_->focus(on);
}
/// The engine has the keys to itself while the page is in use, so the shortcuts of the app are carried out from here.
bool Browser::passOn(QKeyEvent &e)
{
    const KeyShortcut s(e);
    if (!s.isValid() || !s.worksWhileTyping() || KeyShortcut::isRecording) return false;
    static const QString editing = QStringLiteral("ACVXZY");
    if ((s.modifiers & ~quint32(KeyShortcut::Shift)) == KeyShortcut::Command && !s.character().isEmpty() && editing.contains(s.character())) return false;
    if (firstKeys && firstKeys(s, e.isAutoRepeat())) return true;
    return !e.isAutoRepeat() && engine->context->ui()->trigger(s, true);
}
/// The keys every browser has, by their place, so that they work with every alphabet.
bool Browser::key(QKeyEvent &e)
{
    const KeyShortcut s(e);
    if (!s.isValid()) return false;
    if (s.modifiers == KeyShortcut::Command) switch (s.keyCode) {
    case 37: typeAddress(); return true;             // L
    case 15: if (!e.isAutoRepeat()) reload(); return true; // R
    case 33: back(); return true;                    // [
    case 30: forward(); return true;                 // ]
    case 24: case 69: zoom(1); return true;          // +
    case 27: case 78: zoom(-1); return true;         // -
    case 29: case 82: zoom(0); return true;          // 0
    default: break;
    }
#ifndef Q_OS_MACOS
    if (s.modifiers == KeyShortcut::Option) switch (s.keyCode) {
    case 2: typeAddress(); return true;              // D
    case 123: back(); return true;                   // Left
    case 124: forward(); return true;                // Right
    default: break;
    }
#endif
    return false;
}

// MARK: The page in the main window

PagePanel::PagePanel(QQuickItem *parent) : QQuickItem(parent)
{
    setAcceptedMouseButtons(Qt::AllButtons);
    setAcceptHoverEvents(true);
    setFlag(ItemIsFocusScope, false);
    setActiveFocusOnTab(true);
    qApp->installEventFilter(this);
}
PagePanel::~PagePanel() { if (browser_) browser_->detach(this); }
void PagePanel::setBrowser(Browser *b)
{
    if (b == browser_) return;
    if (browser_) { browser_->disconnect(this); browser_->detach(this); }
    delete picture;
    browser_ = b;
    if (b) {
        picture = SurfaceItem::make(b->picture, this);
        connect(b, &Browser::cursorChanged, this, [this] { setCursor(browser_->cursor()); });
        if (window()) b->attach(this);
    }
    emit browserChanged();
}
double PagePanel::ratio() const { return window() ? window()->effectiveDevicePixelRatio() : 1; }
bool PagePanel::isSeen(bool anyWindow) const { return isVisible() && window() && (anyWindow || (window()->isVisible() && window()->visibility() != QWindow::Minimized)) && width() > 10 && height() > 10; }
void PagePanel::watch(QQuickWindow *w)
{
    if (watched) disconnect(watched, nullptr, this, nullptr);
    watched = w;
    if (!w) return;
    const auto moved = [this] { if (browser_) browser_->moved(); };
    connect(w, &QWindow::visibilityChanged, this, moved);
    connect(w, &QWindow::xChanged, this, moved);
    connect(w, &QWindow::yChanged, this, moved);
}
void PagePanel::itemChange(ItemChange c, const ItemChangeData &d)
{
    QQuickItem::itemChange(c, d);
    if (c == ItemSceneChange) { watch(d.window); if (browser_) { if (d.window) browser_->attach(this); else browser_->detach(this); } }
    else if ((c == ItemVisibleHasChanged || c == ItemDevicePixelRatioHasChanged) && browser_) browser_->moved();
}
void PagePanel::geometryChange(const QRectF &now, const QRectF &before) { QQuickItem::geometryChange(now, before); if (picture) picture->setSize(now.size()); if (browser_) browser_->moved(); }
void PagePanel::mouse(QMouseEvent *e)
{
    e->accept();
    if (browser_ && browser_->page()) browser_->page()->mouse(e->type(), e->position() * ratio(), e->button(), e->buttons(), e->modifiers());
}
void PagePanel::hoverMoveEvent(QHoverEvent *e) { if (browser_ && browser_->page()) browser_->page()->mouse(QEvent::MouseMove, e->position() * ratio(), Qt::NoButton, Qt::NoButton, e->modifiers()); }
void PagePanel::hoverLeaveEvent(QHoverEvent *) { if (browser_ && browser_->page()) browser_->page()->leave(); }
void PagePanel::wheelEvent(QWheelEvent *e)
{
    e->accept();
    if (!browser_ || !browser_->page()) return;
    if (e->modifiers() & Qt::ControlModifier) { if (const int d = e->angleDelta().y(); std::abs(d) >= 60) browser_->zoom(d > 0 ? 1 : -1); return; }
    browser_->page()->wheel(e->position() * ratio(), e->angleDelta(), e->buttons(), e->modifiers());
}
void PagePanel::focusInEvent(QFocusEvent *) { if (browser_) browser_->setKeys(true); }
void PagePanel::keyPressEvent(QKeyEvent *e) { e->setAccepted(browser_ && browser_->key(*e)); }
bool PagePanel::eventFilter(QObject *o, QEvent *e)
{
    if (o != watched || !browser_) return false;
    // The page may have the keys without this window knowing of it. Whoever clicks elsewhere wants them there.
    if (e->type() == QEvent::MouseButtonPress && !contains(mapFromScene(static_cast<QMouseEvent *>(e)->position()))) browser_->setKeys(false);
    else if (e->type() == QEvent::KeyPress && hasActiveFocus()) return browser_->key(*static_cast<QKeyEvent *>(e));
    return false;
}

} // namespace amvon
