#include "Automation/Network/Api.h"
#include "Stage.h"
#include <QImage>
#include <QTcpServer>
#include <QTcpSocket>
#include <QWebSocket>

using namespace amvon;

namespace {

AccessRecord codes() { AccessRecord r; r.control = StoredSecret("ABCD-2345", true, 1000); r.view = StoredSecret("Only watch", false, 1000); return r; }

struct Reply {
    int status = 0;
    QHash<QByteArray, QByteArray> headers;
    QByteArray body;
    QJsonObject json() const { return QJsonDocument::fromJson(body).object(); }
};
using Extra = QList<std::pair<QByteArray, QByteArray>>;

/// A real server on a free local port, closed when the test ends.
struct Rig : Stage {
    Auth auth{codes()};
    RemoteApi api{c()};
    std::unique_ptr<NetworkServer> server = std::make_unique<NetworkServer>(&auth);
    quint16 port = 0;
    Rig()
    {
        server->handler = [this](const HttpRequest &r, const PairedDevice &d, NetworkServer::Answer a) { QMetaObject::invokeMethod(&api, [this, r, d, a] { api.handle(r, d, a); }); };
        server->socketHandler = [this](const QByteArray &t, const PairedDevice &d, NetworkServer::Reply a) { QMetaObject::invokeMethod(&api, [this, t, d, a] { a(api.handleSocket(t, d)); }); };
        server->socketsChanged = [this](const QHash<QUuid, int> &s) { QMetaObject::invokeMethod(&api, [this, on = !s.isEmpty()] { api.setWatched(on); }); };
        server->stateChanged = [this](const NetworkServer::State &s) { QMetaObject::invokeMethod(&api, [this, s] { if (s.kind == NetworkServer::State::Kind::Running) port = s.port; }); };
        api.publish = [this](const QByteArray &t, const QByteArray &d) { server->publish(t, d); };
        server->start(QStringLiteral("127.0.0.1"), 0, {QStringLiteral("studio.local")});
        if (!until([&] { return port != 0; })) qFatal("the server did not start");
    }
    ~Rig() { server.reset(); QCoreApplication::removePostedEvents(&api); }
    QByteArray base() const { return "http://127.0.0.1:" + QByteArray::number(port); }
    QByteArray host() const { return "127.0.0.1:" + QByteArray::number(port); }
    QByteArray controlKey() { return auth.issue(Role::Control, "Test").key; }
    QByteArray viewKey() { return auth.issue(Role::View, "Test").key; }

    /// Sends exact bytes and returns what comes back until the other side closes, or one whole answer.
    QByteArray raw(const QByteArray &s, bool untilClosed = false) const
    {
        QTcpSocket t;
        t.connectToHost(QHostAddress::LocalHost, port);
        QByteArray got;
        bool sent = false;
        until([&] {
            if (!sent && t.state() == QAbstractSocket::ConnectedState) { t.write(s); sent = true; }
            got += t.readAll();
            const auto head = got.indexOf("\r\n\r\n");
            if (!untilClosed && head >= 0) {
                const auto i = got.indexOf("Content-Length: ");
                const auto n = i < 0 || i > head ? 0 : got.mid(i + 16, got.indexOf('\r', i) - i - 16).toLongLong();
                if (got.size() >= head + 4 + n) return true;
            }
            return sent && t.state() == QAbstractSocket::UnconnectedState;
        });
        got += t.readAll();
        return got;
    }
    static Reply parse(const QByteArray &s)
    {
        Reply r;
        const auto end = s.indexOf("\r\n\r\n");
        const auto lines = s.left(end).split('\n');
        r.status = lines.first().split(' ').value(1).toInt();
        for (qsizetype i = 1; i < lines.size(); ++i) { const auto c = lines[i].indexOf(':'); r.headers.insert(lines[i].left(c).toLower(), lines[i].mid(c + 1).trimmed()); }
        r.body = s.mid(end + 4);
        return r;
    }
    Reply get(const QByteArray &path, const QByteArray &key = {}, const Extra &extra = {}) const
    {
        QByteArray s = "GET " + path + " HTTP/1.1\r\nHost: " + host() + "\r\n";
        if (!key.isEmpty()) s += "Authorization: Bearer " + key + "\r\n";
        for (const auto &[k, v] : extra) s += k + ": " + v + "\r\n";
        return parse(raw(s + "\r\n"));
    }
    Reply post(const QByteArray &path, const QByteArray &body, const QByteArray &key = {}, const Extra &extra = {}, const QByteArray &type = "application/json") const
    {
        QByteArray s = "POST " + path + " HTTP/1.1\r\nHost: " + host() + "\r\nContent-Type: " + type + "\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n";
        if (!key.isEmpty()) s += "Authorization: Bearer " + key + "\r\n";
        for (const auto &[k, v] : extra) s += k + ": " + v + "\r\n";
        return parse(raw(s + "\r\n" + body));
    }
    Reply act(const QJsonObject &o, const QByteArray &key) const { return post("/api/v1/command", QJsonDocument(o).toJson(QJsonDocument::Compact), key); }
};

/// A client of the live updates, made by others: Qt's own.
struct Live {
    QWebSocket socket;
    QList<QJsonObject> got;
    Live(const Rig &r, const QByteArray &key)
    {
        QObject::connect(&socket, &QWebSocket::textMessageReceived, &socket, [this](const QString &s) { got.append(QJsonDocument::fromJson(s.toUtf8()).object()); });
        QNetworkRequest q(QUrl(QStringLiteral("ws://127.0.0.1:%1/api/v1/live").arg(r.port)));
        q.setRawHeader("Authorization", "Bearer " + key);
        socket.open(q);
        until([&] { return socket.state() == QAbstractSocket::ConnectedState; });
    }
    /// The next message of a topic that is as wanted; earlier ones are thrown away.
    std::optional<QJsonObject> message(const QString &topic, const std::function<bool(const QJsonObject &)> &ok = [](const auto &) { return true; }, int ms = 5000)
    {
        std::optional<QJsonObject> hit;
        until([&] {
            while (!got.isEmpty() && !hit) {
                const auto o = got.takeFirst();
                if (o["topic"].toString() != topic) continue;
                const auto body = o.contains("data") ? o["data"].toObject() : o;
                if (ok(body)) hit = body;
            }
            return hit.has_value();
        }, ms);
        return hit;
    }
    int closeCode() { until([&] { return socket.state() == QAbstractSocket::UnconnectedState; }); return int(socket.closeCode()); }
};

} // namespace

class ServerTests : public QObject {
    Q_OBJECT
private slots:
    void asksForACode()
    {
        Rig r;
        for (const char *p : {"status", "libraries", "playlists", "controls", "presentations/x", "live", "nothing"}) QVERIFY2(r.get(QByteArray("/api/v1/") + p).status == 401, p);
        QCOMPARE(r.post("/api/v1/command", R"({"action":"next"})").status, 401); QCOMPARE(r.get("/api/v1/status", "wrong").status, 401);
        const auto hello = r.get("/api/v1/hello"); QCOMPARE(hello.body, R"({"api":1,"app":"Amvon","role":null})"); QCOMPARE(hello.headers["cache-control"], "no-store");
        for (const char *p : {"/", "/remote", "/stage", "/remote.js", "/stage.js", "/style.css", "/icon.svg", "/favicon.ico"}) {
            const auto x = r.get(p); QVERIFY2(x.status == 200 && !x.body.isEmpty(), p); QCOMPARE(x.headers["x-frame-options"], "DENY"); QVERIFY(x.headers["content-security-policy"].startsWith("default-src 'none'")); QVERIFY(x.headers["content-security-policy"].contains("ws://" + r.host()));
        }
        QVERIFY(r.get("/").body.contains("<title>Amvon remote</title>")); QVERIFY(r.get("/stage").body.contains("/stage.js")); QVERIFY(!r.get("/remote.js").body.contains("the Mac"));
        const auto font = r.get("/unbounded.ttf"); QCOMPARE(font.status, 200); QCOMPARE(font.headers["content-type"], "font/ttf"); QVERIFY(font.body.startsWith(QByteArray("\0\1\0\0", 4)));
        QCOMPARE(r.get("/etc/passwd").status, 401);
        const auto head = r.raw("HEAD / HTTP/1.1\r\nHost: " + r.host() + "\r\nConnection: close\r\n\r\n", true); QVERIFY(head.startsWith("HTTP/1.1 200")); QVERIFY(head.endsWith("\r\n\r\n"));
    }
    void signsInAndOut()
    {
        Rig r;
        QCOMPARE(r.post("/api/v1/login", R"({"password":"nope"})").status, 401); QCOMPARE(r.post("/api/v1/login", R"({"name":"x"})").status, 400); QCOMPARE(r.get("/api/v1/login").status, 405);
        const auto x = r.post("/api/v1/login", R"({"password":"abcd2345","name":"Phone"})"); const auto key = x.json()["token"].toString().toLatin1();
        QCOMPARE(key.size(), 43); QCOMPARE(x.json()["role"].toString(), "control"); QVERIFY(x.headers["set-cookie"].contains("HttpOnly")); QVERIFY(x.headers["set-cookie"].contains("SameSite=Strict")); QCOMPARE(r.auth.snapshot().devices.first().name, "Phone");
        QCOMPARE(r.get("/api/v1/status", {}, {{"Cookie", "amvon=" + key}}).json()["role"].toString(), "control"); QCOMPARE(r.get("/api/v1/hello", key).json()["role"].toString(), "control");
        QCOMPARE(r.post("/api/v1/logout", "{}", key).status, 200); QCOMPARE(r.get("/api/v1/status", key).status, 401);
    }
    void locksAfterWrongCodes()
    {
        Rig r; int last = 0;
        for (int i = 0; i < 6; ++i) last = r.post("/api/v1/login", R"({"password":"nope"})").status;
        QCOMPARE(last, 429); const auto x = r.post("/api/v1/login", R"({"password":"abcd2345"})"); QCOMPARE(x.status, 429); QVERIFY(x.headers["retry-after"].toInt() > 0); QVERIFY(x.json()["error"].toString().startsWith("Too many attempts. Try again in "));
    }
    void viewersOnlyWatch()
    {
        Rig r; const auto key = r.viewKey(); auto *d = r.sample();
        QCOMPARE(r.get("/api/v1/status", key).json()["role"].toString(), "view"); QCOMPARE(r.get("/api/v1/presentations/" + Catalog::id(d->path()).toLatin1(), key).status, 200);
        for (const char *a : {"next", "clearAll", "trigger"}) QCOMPARE(r.act({{"action", a}}, key).status, 403);
        QVERIFY(!r.live()->slide());
        Live s(r, key); s.socket.sendTextMessage(R"({"action":"next","request":7})"); const auto x = s.message("reply"); QVERIFY(x);
        QCOMPARE((*x)["ok"].toBool(true), false); QCOMPARE((*x)["status"].toInt(), 403); QCOMPARE((*x)["request"].toInt(), 7); QVERIFY(!r.live()->slide());
    }
    void refusesOtherPagesAndNames()
    {
        Rig r; const auto key = r.controlKey(), port = QByteArray::number(r.port);
        const QByteArray body = R"({"action":"clearAll"})";
        for (const auto &o : {QByteArray("http://evil.example"), QByteArray("null"), "https://127.0.0.1:" + port, QByteArray("http://127.0.0.1:1"), "http://localhost:" + port}) QVERIFY2(r.post("/api/v1/command", body, key, {{"Origin", o}}).status == 403, o);
        QCOMPARE(r.post("/api/v1/command", body, key, {{"Origin", r.base()}}).status, 200);
        QCOMPARE(r.get("/api/v1/status", key, {{"Sec-Fetch-Site", "cross-site"}}).status, 403);
        QCOMPARE(r.get("/remote.js", {}, {{"Sec-Fetch-Site", "cross-site"}, {"Sec-Fetch-Mode", "no-cors"}}).status, 403); QCOMPARE(r.get("/", {}, {{"Sec-Fetch-Site", "cross-site"}, {"Sec-Fetch-Mode", "navigate"}}).status, 200);
        // A cookie travels by itself, so it needs proof of where the request comes from. A key in a header does not.
        QCOMPARE(r.post("/api/v1/command", body, {}, {{"Cookie", "amvon=" + key}}).status, 403); QCOMPARE(r.post("/api/v1/command", body, {}, {{"Cookie", "amvon=" + key}, {"Origin", r.base()}}).status, 200);
        QCOMPARE(r.post("/api/v1/command", body, key, {}, "text/plain").status, 415);
        const QList<std::pair<QByteArray, int>> hosts{{"evil.example:" + port, 421}, {"127.0.0.1:1", 421}, {"127.0.0.1", 421}, {"studio.local:" + port, 200}, {"localhost:" + port, 200}, {"[::1]:" + port, 200}, {"192.168.1.9:" + port, 200}, {"127.0.0.1.evil.example:" + port, 421}, {"[::1", 421}, {"1:" + port, 421}};
        for (const auto &[h, code] : hosts) QVERIFY2(Rig::parse(r.raw("GET / HTTP/1.1\r\nHost: " + h + "\r\nConnection: close\r\n\r\n")).status == code, h);
        QCOMPARE(Rig::parse(r.raw("GET / HTTP/1.1\r\nConnection: close\r\n\r\n")).status, 421); QCOMPARE(Rig::parse(r.raw("OPTIONS /api/v1/command HTTP/1.1\r\nHost: " + r.host() + "\r\nConnection: close\r\n\r\n")).status, 405);
        const QByteArray upgrade = "GET /api/v1/live HTTP/1.1\r\nHost: " + r.host() + "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nCookie: amvon=" + key + "\r\n";
        QCOMPARE(Rig::parse(r.raw(upgrade + "Origin: http://evil.example\r\n\r\n")).status, 403); QCOMPARE(Rig::parse(r.raw(upgrade + "\r\n")).status, 403); QCOMPARE(Rig::parse(r.raw(upgrade + "Origin: " + r.base() + "\r\n\r\n")).status, 101);
        QCOMPARE(Rig::parse(r.raw(QByteArray(upgrade).replace("Version: 13", "Version: 8") + "Origin: " + r.base() + "\r\n\r\n")).status, 400);
    }
    void survivesBrokenAndHugeRequests()
    {
        Rig r; const auto key = r.controlKey(), head = "Host: " + r.host() + "\r\n";
        const QList<std::pair<QByteArray, int>> broken{{"nonsense\r\n\r\n", 400}, {"GET / HTTP/1.1\r\nHost: a\r\nHost: b\r\n\r\n", 400}, {"POST /api/v1/command HTTP/1.1\r\n" + head + "Content-Length: 100000000\r\n\r\n", 413}, {"GET / HTTP/1.1\r\n" + head + "X: " + QByteArray(40000, 'a') + "\r\n\r\n", 431}, {"POST / HTTP/1.1\r\n" + head + "Transfer-Encoding: chunked\r\n\r\n", 501}};
        for (const auto &[s, code] : broken) QCOMPARE(Rig::parse(r.raw(s)).status, code);
        QCOMPARE(r.post("/api/v1/command", "{not json", key).status, 400); QCOMPARE(r.post("/api/v1/command", "[\"a\"]", key).status, 400); QCOMPARE(r.post("/api/v1/command", QByteArray(60000, '\0'), key).status, 400); QCOMPARE(r.post("/api/v1/command", QByteArray(60000, '['), key).status, 400);
        QCOMPARE(r.act({{"action", 5}}, key).status, 400); QCOMPARE(r.act({{"action", "format disk"}}, key).status, 400); QCOMPARE(r.act({}, key).status, 400); QCOMPARE(r.get("/api/v1/command", key).status, 405); QCOMPARE(r.post("/api/v1/status", "{}", key).status, 405); QCOMPARE(r.get("/api/v2/status", key).status, 404); QCOMPARE(r.get("/api/v1/status/more", key).status, 404);
        Live s(r, key); QVERIFY(s.message("live")); s.socket.sendTextMessage(QString(100000, 'x')); QCOMPARE(s.closeCode(), 1009);
        Live flood(r, key); QVERIFY(flood.message("live")); for (int i = 0; i < 120; ++i) flood.socket.sendTextMessage("{}"); flood.socket.flush(); QCOMPARE(flood.closeCode(), 1008);
        QCOMPARE(r.get("/api/v1/status", key).status, 200);
    }
    void answersRequestsInARow()
    {
        Rig r; const auto one = "GET /api/v1/hello HTTP/1.1\r\nHost: " + r.host() + "\r\n";
        const auto x = r.raw(one + "\r\n" + one + "\r\n" + one + "Connection: close\r\n\r\n", true); QCOMPARE(x.count("HTTP/1.1 200"), 3); QCOMPARE(x.count("Connection: close"), 1);
    }
    void forgettingADeviceClosesItsSocket() { Rig r; const auto d = r.auth.issue(Role::Control, "Lost phone"); Live s(r, d.key); QVERIFY(s.message("live")); r.auth.revoke({d.device.id}); QCOMPARE(s.closeCode(), 4401); }
    void takesOnlySoManyConnectionsFromOnePlace()
    {
        Rig r; std::vector<std::unique_ptr<QTcpSocket>> all;
        for (int i = 0; i < 26; ++i) { all.push_back(std::make_unique<QTcpSocket>()); all.back()->connectToHost(QHostAddress::LocalHost, r.port); }
        const auto open = [&] { return std::count_if(all.begin(), all.end(), [](const auto &s) { return s->state() == QAbstractSocket::ConnectedState; }); };
        QVERIFY(until([&] { return std::all_of(all.begin(), all.end(), [](const auto &s) { return s->state() != QAbstractSocket::ConnectingState; }) && open() == 24; }));
    }
    void saysWhenThePortIsTaken()
    {
        QTcpServer other; QVERIFY(other.listen(QHostAddress::LocalHost)); Stage s; Auth auth{codes()}; NetworkServer server(&auth); QMutex lock; NetworkServer::State state;
        server.stateChanged = [&](const auto &x) { const QMutexLocker l(&lock); state = x; }; const auto now = [&] { const QMutexLocker l(&lock); return state; };
        server.start("127.0.0.1", other.serverPort(), {}); QVERIFY(until([&] { return now().kind == NetworkServer::State::Kind::Failed; })); QCOMPARE(now().problem, QStringLiteral("Port %1 is already used by another program. Choose another port.").arg(other.serverPort()));
        server.start("192.0.2.1", 0, {}); QVERIFY(until([&] { return now().problem == "This network is not connected now."; }));
        server.start("127.0.0.1", 0, {}); QVERIFY(until([&] { return now().kind == NetworkServer::State::Kind::Running; })); server.stop(); QVERIFY(until([&] { return now().kind == NetworkServer::State::Kind::Stopped; }));
    }
};
AMVON_TEST(ServerTests)

class ApiTests : public QObject {
    Q_OBJECT
    static const QJsonArray list(const Reply &r, const char *key) { return r.json()[QLatin1StringView(key)].toArray(); }
private slots:
    void listsLibrariesAndSlides()
    {
        Rig r; const auto key = r.controlKey(); auto *d = r.sample(); const auto id = Catalog::id(d->path()).toLatin1(); auto *ws = r.workspace.get();
        const auto libraries = list(r.get("/api/v1/libraries", key), "libraries"); QCOMPARE(libraries[0]["count"].toInt(), 1); const auto library = libraries[0]["id"].toString().toLatin1();
        QCOMPARE(list(r.get("/api/v1/libraries/" + library + "?search=SAM", key), "presentations")[0]["id"].toString().toLatin1(), id); QVERIFY(list(r.get("/api/v1/libraries/" + library + "?search=other", key), "presentations").isEmpty());
        const auto p = r.get("/api/v1/presentations/" + id, key); const auto slides = list(p, "slides"); QCOMPARE(slides.size(), 3);
        QCOMPARE(slides[0]["text"].toString(), "First words"); QCOMPARE(slides[2]["text"].toString(), "Third words"); QCOMPARE(slides[2]["position"].toInt(), 2); QCOMPARE(slides[0]["enabled"].toBool(), true); QCOMPARE(p.json()["width"].toInt(), 1920); QVERIFY(!p.body.contains(ws->root.toUtf8()));
        const auto path = "/api/v1/presentations/" + id + "/slides/" + slides[1]["slide"].toString().toLatin1() + "/thumbnail?width=200"; const auto t = r.get(path, key);
        QCOMPARE(t.headers["content-type"], "image/jpeg"); QCOMPARE(QImage::fromData(t.body).size(), QSize(200, 113)); QCOMPARE(t.headers["etag"], '"' + slides[1]["version"].toString().toLatin1() + "-200\""); QCOMPARE(t.headers["cache-control"], "private, max-age=86400");
        const auto again = r.get(path, key, {{"If-None-Match", t.headers["etag"]}}); QCOMPARE(again.status, 304); QVERIFY(again.body.isEmpty()); QCOMPARE(r.get("/api/v1/presentations/" + id + "/slides/none/thumbnail", key).status, 404);
        Playlist l; l.name = "Sunday"; const auto entry = [](const char *n, const PlaylistItem::Content &c) { PlaylistItem i; i.name = n; i.content = c; return i; };
        l.items = {entry("Start", PlaylistItem::Content::header(ProColor::white())), entry("Sample", PlaylistItem::Content::presentation(d->path())), entry("Elsewhere", PlaylistItem::Content::presentation("/etc/hosts"))}; ws->playlists.set({l});
        const auto items = list(r.get("/api/v1/playlists/" + text(l.id).toLatin1(), key), "items"); QCOMPARE(items[0]["kind"].toString(), "header"); QCOMPARE(items[0]["color"].toString(), "#ffffff"); QCOMPARE(items[1]["presentation"].toString().toLatin1(), id); QVERIFY(items[2]["presentation"].isNull()); QCOMPARE(list(r.get("/api/v1/playlists", key), "playlists").size(), 1);
        QCOMPARE(r.get("/api/v1/playlists/none", key).status, 404); QCOMPARE(r.get("/api/v1/libraries/none", key).status, 404);
    }
    void opensNothingOutsideLibraries()
    {
        Rig r; const auto key = r.controlKey(); auto *ws = r.workspace.get(); const auto &l = ws->libraries().first(); const QString outside = ws->root + "/Secret.pro", link = l.path + "/Link.pro";
        QVERIFY(files::write(outside, ProPresentation("Secret").encoded()));
#ifndef Q_OS_WIN // Windows allows links to files only to its administrators.
        QVERIFY(QFile::link(outside, link)); ws->reloadLibraries();
        QVERIFY(list(r.get("/api/v1/libraries/" + Catalog::id(l.path).toLatin1(), key), "presentations").isEmpty());
#endif
        for (const auto &p : {Catalog::id(outside).toLatin1(), Catalog::id(link).toLatin1(), QByteArray("..%2F..%2FSecret"), QByteArray("%2Fetc%2Fpasswd"), QByteArray("..")}) QVERIFY2(r.get("/api/v1/presentations/" + p, key).status == 404, p);
        QCOMPARE(r.act({{"action", "trigger"}, {"presentation", outside}}, key).status, 404);
    }
    void runsEveryAction()
    {
        Rig r; const auto key = r.controlKey(); auto *c = r.c(); auto *live = r.live(); auto *ws = r.workspace.get(); auto *d = r.sample(); const auto id = Catalog::id(d->path());
        const auto ok = [&](const QJsonObject &o) { const auto x = r.act(o, key); if (x.status != 200) qWarning() << o << x.body; return x.status == 200; };
        const auto no = [&](const QJsonObject &o) { return r.act(o, key).status; };
        QVERIFY(ok({{"action", "next"}})); QCOMPARE(live->slideIndex(), 0); QVERIFY(ok({{"action", "next"}})); QVERIFY(ok({{"action", "previous"}})); QCOMPARE(live->slideIndex(), 0); QCOMPARE(no({{"action", "previous"}}), 409);
        QVERIFY(ok({{"action", "trigger"}, {"presentation", id}, {"position", 2}})); QCOMPARE(live->slideIndex(), 2); QVERIFY(ok({{"action", "slideNumber"}, {"number", 1}})); QCOMPARE(live->slideIndex(), 0); QCOMPARE(no({{"action", "slideNumber"}, {"number", 9}}), 404);
        QVERIFY(ok({{"action", "trigger"}, {"presentation", id}, {"slide", d->content().sequence()[1].cue.id()}})); QCOMPARE(live->slideIndex(), 1); QCOMPARE(no({{"action", "trigger"}, {"presentation", id}, {"position", 9}}), 404); QCOMPARE(no({{"action", "trigger"}}), 400); QCOMPARE(no({{"action", "trigger"}, {"presentation", id}, {"slide", "none"}}), 404);
        // A presentation that is an announcement plays on its own layer, whoever asks for it.
        const auto path = "/api/v1/presentations/" + id.toLatin1(); QCOMPARE(r.get(path, key).json()["announcement"].toBool(true), false); d->edit("Announce", [](ProPresentation &p) { p.setAnnouncement(true); }); QCOMPARE(r.get(path, key).json()["announcement"].toBool(), true);
        QVERIFY(ok({{"action", "trigger"}, {"presentation", id}, {"position", 2}})); QCOMPARE(live->announcement()->index, 2); QCOMPARE(live->slideIndex(), 1);
        QVERIFY(ok({{"action", "clear"}, {"layer", "announcements"}})); QVERIFY(!live->announcement()); d->edit("Back", [](ProPresentation &p) { p.setAnnouncement(false); });
        QVERIFY(ok({{"action", "clear"}, {"layer", "slide"}})); QVERIFY(!live->slide()); QCOMPARE(no({{"action", "clear"}, {"layer", "roof"}}), 404); QCOMPARE(no({{"action", "clear"}, {"layer", "mask"}}), 404); QCOMPARE(no({{"action", "clear"}}), 400);

        LookSpec look; look.name = "Wide"; PropSpec p; p.name = "Logo"; MacroSpec m; m.name = "Hello"; m.commands = {sign("from macro")}; ws->looks.edit([&](auto &l) { l.append(look); }); ws->props.set({p}); ws->macros.set({m});
        QList<Command> asked; c->commands()->add([&](const Command &x) { using K = Command::Kind; if (x.kind == K::Timer || x.kind == K::ShowTimer || x.kind == K::Playlist || x.kind == K::Macro || x.kind == K::Prop) { asked.append(x); if (x.kind == K::Prop) { auto l = live->props(); l.removeAll(x.id); if (x.on) l.append(x.id); live->setProps(l); } return true; } return false; });
        QVERIFY(ok({{"action", "look"}, {"name", "wide"}})); QCOMPARE(live->look(), look.id); QVERIFY(ok({{"action", "macro"}, {"id", m.id.toLower()}})); QCOMPARE(asked.takeLast(), Command::macro(m.id, m.name)); QCOMPARE(no({{"action", "macro"}, {"name", "none"}}), 404); QCOMPARE(no({{"action", "macro"}}), 400);
        QVERIFY(ok({{"action", "prop"}, {"name", "Logo"}})); QCOMPARE(live->props(), QList{p.id}); QVERIFY(ok({{"action", "prop"}, {"name", "Logo"}})); QVERIFY(live->props().isEmpty()); QVERIFY(ok({{"action", "prop"}, {"name", "Logo"}, {"on", 1}})); QCOMPARE(live->props(), QList{p.id});
        for (const char *gone : {"message", "stageMessage", "clearGroup"}) QCOMPARE(no({{"action", gone}, {"name", "x"}, {"text", "x"}}), 400);
        const MediaItem audio("Song", "/x.mp3", MediaItem::Kind::Audio); MediaPlaylist bin; bin.name = "Music"; bin.isAudio = true; bin.items = {audio}; MediaPlaylist dj; dj.name = "Entrance"; dj.isAudio = true; dj.dj = DJRules{}; ws->media.set({bin, dj});
        QVERIFY(ok({{"action", "audio"}, {"id", text(audio.id)}})); QCOMPARE(live->audio()->item, audio); QCOMPARE(no({{"action", "media"}, {"id", text(audio.id)}}), 404);
        asked.clear(); QVERIFY(ok({{"action", "playlist"}, {"name", "entrance"}})); QVERIFY(ok({{"action", "playlist"}, {"id", text(dj.id)}, {"press", true}})); QCOMPARE(asked, (QList{Command::playlist(dj.id, Command::PlaylistCommand::Play), Command::playlist(dj.id, Command::PlaylistCommand::Press)})); QCOMPARE(no({{"action", "playlist"}, {"name", "Music"}}), 404);
        QCOMPARE(no({{"action", "transport"}, {"layer", "audio"}, {"do", "pause"}}), 409); Deck deck; c->playback = &deck;
        QVERIFY(ok({{"action", "transport"}, {"layer", "audio"}, {"do", "seek"}, {"seconds", 12.5}})); QCOMPARE(deck.done.size(), 1); QVERIFY(deck.done[0].kind == PlaybackAction::Kind::Seek); QCOMPARE(deck.done[0].seconds, 12.5); QCOMPARE(no({{"action", "transport"}, {"layer", "slide"}, {"do", "play"}}), 400); QCOMPARE(no({{"action", "transport"}, {"layer", "audio"}, {"do", "seek"}, {"seconds", -1}}), 400); QCOMPARE(no({{"action", "transport"}, {"layer", "audio"}, {"do", "skip"}}), 400);
        TimerSpec timer; timer.name = "Break"; timer.kind = TimerSpec::Kind::countdown(60); ws->timers.set({timer}); asked.clear();
        for (const char *what : {"start", "show", "hide"}) QVERIFY(ok({{"action", "timer"}, {"name", "Break"}, {"do", what}}));
        QCOMPARE(asked, (QList{Command::timer(timer.id, Command::TimerCommand::Start), Command::showTimer(timer.id, true), Command::showTimer(timer.id, false)})); QCOMPARE(no({{"action", "timer"}, {"name", "Break"}, {"do", "dance"}}), 400);
        const LiveTimer shown{timer.id, *ProCue::blank().slide(), {}}; live->setShownTimer(shown); const auto on = r.get("/api/v1/status", key).json()["live"].toObject(); QCOMPARE(on["timer"].toString(), text(timer.id)); QCOMPARE(on["layers"]["timers"].toBool(), true);
        for (const char *name : {"timers", "messages"}) { live->setShownTimer(shown); QVERIFY(ok({{"action", "clear"}, {"layer", name}})); QVERIFY(!live->shownTimer()); }
        QCOMPARE(no({{"action", "record"}}), 409); QCOMPARE(no({{"action", "timeline"}, {"presentation", id}}), 409); QVERIFY(ok({{"action", "clearAll"}})); QVERIFY(!live->audio());
        const auto controls = r.get("/api/v1/controls", key).json(); QCOMPARE(controls["timers"][0]["name"].toString(), "Break"); QCOMPARE(controls["macros"][0]["color"].toString(), "#666673"); QCOMPARE(controls["media"][0]["items"][0]["kind"].toString(), "audio"); QVERIFY(!controls.contains("messages") && !controls.contains("clearGroups"));
        c->playback = nullptr;
    }
    void sendsLiveUpdates()
    {
        Rig r; auto *d = r.sample(); Live s(r, r.controlKey());
        const auto first = s.message("live"); QVERIFY(first); QVERIFY((*first)["slide"].isNull()); QCOMPARE((*first)["current"].toString(), Catalog::id(d->path()));
        s.socket.sendTextMessage(R"({"action":"next","request":"a"})"); const auto x = s.message("live", [](const auto &o) { return !o["slide"].isNull(); }); QVERIFY(x);
        const auto slide = (*x)["slide"].toObject(); QCOMPARE(slide["text"].toString(), "First words"); QCOMPARE(slide["nextText"].toString(), "Second words"); QCOMPARE(slide["presentation"].toString(), Catalog::id(d->path())); QCOMPARE(slide["total"].toInt(), 3);
        TimerSpec t; t.name = "T"; t.kind = TimerSpec::Kind::countdown(5); r.workspace->timers.set({t}); r.live()->setTimerText({{t.id, "0:05"}}); r.live()->setTimerColor({{t.id, ProColor{1, 0, 0}}});
        const auto clock = s.message("clock", [&](const auto &o) { return o["timers"].toObject()[text(t.id)].toString() == "0:05"; }); QVERIFY(clock); QCOMPARE((*clock)["timerColors"].toObject()[text(t.id)].toString(), "#ff0000"); QVERIFY(s.message("lists", [](const auto &o) { return o["revision"].toInt() > 1; }));
        r.live()->clear(OutputLayer::Slide); QVERIFY(s.message("live", [](const auto &o) { return o["slide"].isNull(); })); Live late(r, r.viewKey()); QVERIFY(late.message("clock"));
    }
    void positionsKeepMovingWhileMusicPlays()
    {
        Rig r; Deck deck; r.c()->playback = &deck; Live s(r, r.viewKey()); QVERIFY(s.message("clock", [](const auto &o) { return o["audio"]["playing"].toBool(); }));
        deck.status->position = 7.26; QVERIFY(s.message("clock", [](const auto &o) { return o["audio"]["position"].toDouble() == 7.3; })); deck.status->isPlaying = false; QVERIFY(s.message("clock", [](const auto &o) { return !o["audio"]["playing"].toBool(true); })); r.c()->playback = nullptr;
    }
    void sendsNothingFasterThanTenTimesASecond()
    {
        Rig r; TimerSpec t; r.workspace->timers.set({t}); Live s(r, r.viewKey()); QVERIFY(s.message("clock")); QTest::qWait(150); s.got.clear(); QElapsedTimer e; e.start(); int n = 0;
        while (e.elapsed() < 500) { r.live()->setTimerText({{t.id, QString::number(++n)}}); QTest::qWait(5); }
        QVERIFY2(s.got.size() >= 3 && s.got.size() <= 6, qPrintable(QString::number(s.got.size()))); QVERIFY(s.message("clock", [&](const auto &o) { return o["timers"].toObject()[text(t.id)].toString() == QString::number(n); }));
    }
};
AMVON_TEST(ApiTests)
#include "ServerTests.moc"
