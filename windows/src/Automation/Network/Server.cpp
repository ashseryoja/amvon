#include "Server.h"
#include "Frames.h"
#include "Interfaces.h"
#include "WebPages.h"
#include <QHostAddress>
#include <QJsonDocument>
#include <QMutex>
#include <QPointer>
#include <QSet>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <algorithm>
#ifdef Q_OS_WIN
#include <winsock2.h>
#else
#include <sys/socket.h>
#endif

namespace amvon {

namespace {

using Headers = QList<std::pair<QByteArray, QByteArray>>;

const Headers &safety()
{
    static const Headers h{{"X-Content-Type-Options", "nosniff"}, {"X-Frame-Options", "DENY"}, {"Referrer-Policy", "no-referrer"}, {"Cross-Origin-Resource-Policy", "same-origin"}, {"Cross-Origin-Opener-Policy", "same-origin"}};
    return h;
}
/// Older Safari does not count a WebSocket to the same address as `'self'`, so it is named.
QByteArray policy(const QByteArray &host)
{
    return "default-src 'none'; script-src 'self'; style-src 'self'; img-src 'self'; font-src 'self'; connect-src 'self' ws://" + host + "; base-uri 'none'; form-action 'none'; frame-ancestors 'none'";
}
QByteArray cookie(const QByteArray &key) { return "amvon=" + key + "; Path=/; HttpOnly; SameSite=Strict; Max-Age=" + (key.isEmpty() ? QByteArray("0") : QByteArray::number(int(Auth::lifetime))); }
HttpResponse hello(const std::optional<PairedDevice> &d)
{
    return HttpResponse::json({{QStringLiteral("app"), QStringLiteral("Amvon")}, {QStringLiteral("api"), 1}, {QStringLiteral("role"), d ? QJsonValue(json::name(d->role)) : QJsonValue()}});
}
/// Tells the other side that nothing more comes, while what it still sends can be read.
void endSending(qintptr socket)
{
#ifdef Q_OS_WIN
    ::shutdown(SOCKET(socket), SD_SEND);
#else
    ::shutdown(int(socket), SHUT_WR);
#endif
}
/// Work from other threads for one that may be gone by then.
struct Gate {
    QMutex lock;
    QObject *target = nullptr;
    void post(std::function<void()> f)
    {
        const QMutexLocker l(&lock);
        if (target) QMetaObject::invokeMethod(target, std::move(f), Qt::QueuedConnection);
    }
};

struct Decision {
    enum class Kind { Reply, Login, Logout, Hello, Pass, Upgrade };
    Kind kind = Kind::Reply;
    HttpResponse reply;
    std::optional<PairedDevice> device;
};
Decision refuse(int status, const char *message, bool closes = false) { return {Decision::Kind::Reply, HttpResponse::error(status, QString::fromLatin1(message), closes), {}}; }

} // namespace

class Client;

class NetworkServer::Worker : public QObject {
public:
    Worker(NetworkServer *s, Auth *auth) : server(s), auth(auth), gate(std::make_shared<Gate>())
    {
        gate->target = this;
        passwords.setMaxThreadCount(1);
    }
    void start(const QString &address, quint16 wanted, const QStringList &names);
    void stop() { shutDown(); tell({}); }
    void shutDown();
    void publish(const QByteArray &topic, const QByteArray &data);
    void drop(const QSet<QUuid> &ids);
    void remove(Client *c);
    void reportSockets();
    /// Every request passes here before anything is read or done.
    Decision check(const HttpRequest &r) const;
    bool isOwn(const QByteArray &host) const;
    void tell(const State &s) const { if (server->stateChanged) server->stateChanged(s); }
    void accept();

    NetworkServer *server;
    Auth *auth;
    std::shared_ptr<Gate> gate;
    QThreadPool passwords;
    QTcpServer *listener = nullptr;
    QTimer *ticker = nullptr;
    QList<Client *> clients;
    QStringList known;
    quint16 port = 0;
    QList<std::pair<QByteArray, QByteArray>> latest;
};

/// One connection. Lives on the server's thread.
class Client : public QObject {
public:
    Client(QTcpSocket *s, const QString &address, NetworkServer::Worker *w) : QObject(w), address(address), socket(s), worker(w)
    {
        s->setParent(this);
        s->setSocketOption(QAbstractSocket::LowDelayOption, 1);
        s->setSocketOption(QAbstractSocket::KeepAliveOption, 1);
        s->setReadBufferSize(64 << 10);
        connect(s, &QTcpSocket::readyRead, this, &Client::receive);
        connect(s, &QTcpSocket::bytesWritten, this, &Client::written);
        connect(s, &QTcpSocket::disconnected, this, &Client::cancel);
        connect(s, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) { cancel(); });
        if (s->bytesAvailable()) QMetaObject::invokeMethod(this, &Client::receive, Qt::QueuedConnection);
    }
    const QString address;
    std::optional<PairedDevice> device; ///< after the upgrade

    void cancel()
    {
        if (closed) return;
        closed = true;
        socket->disconnect(this);
        socket->abort();
        worker->remove(this);
        device.reset();
        deleteLater();
    }
    void tick()
    {
        if (lingering) return;
        const double now = steadySeconds();
        if (device) {
            if (now - lastReceived > 60) cancel();
            else if (now - lastPing > 20) { lastPing = now; raw(websocket::frame(9, {})); }
        } else if (requestStarted && now - *requestStarted > 10 && !busy) finish(HttpResponse::error(408, QStringLiteral("The request took too long"), true));
        else if (!busy && now - lastReceived > 75) cancel();
    }
    /// Newer state replaces state that has not left yet, so a slow phone gets fewer updates instead of late ones.
    void push(const QByteArray &topic, const QByteArray &data)
    {
        if (!device) return;
        const auto i = std::find_if(waiting.begin(), waiting.end(), [&](const auto &w) { return w.first == topic; });
        if (i != waiting.end()) i->second = data; else waiting.append({topic, data});
        flush();
    }
    void closeSocket(quint16 code)
    {
        if (closed || lingering) return;
        device.reset();
        waiting.clear();
        replies.clear();
        inbox.clear();
        sendLast(websocket::close(code));
        worker->reportSockets();
    }
    void answered(const HttpResponse &x) { if (!closed && !lingering) done(x); }
    void replied(const QByteArray &d)
    {
        if (closed || lingering) return;
        busy = false;
        replies.append(d);
        flush();
        work();
    }
private:
    void receive()
    {
        while (!closed && socket->bytesAvailable() > 0) {
            const QByteArray data = socket->read(32 << 10);
            if (data.isEmpty()) return;
            if (lingering) {
                drained += data.size();
                if (drained > 4 << 20) cancel();
                continue;
            }
            lastReceived = steadySeconds();
            if (device) { reader.append(data); readFrames(); continue; }
            if (parser.isEmpty()) requestStarted = lastReceived;
            parser.append(data);
            if (busy && parser.waiting() > HttpParser::maxHeader + HttpParser::maxBody) return cancel();
            pump();
        }
    }
    void pump()
    {
        if (busy || closed || lingering || device) return;
        try {
            const auto r = parser.next();
            if (!r) return;
            requestStarted.reset();
            busy = true;
            isHead = r->method == QStringLiteral("HEAD");
            keepsAlive = r->keepsAlive();
            handle(*r);
        } catch (const HttpError &e) { finish(HttpResponse::error(e.status, e.message, true)); }
    }
    void done(HttpResponse x)
    {
        if (!keepsAlive) x.closes = true;
        finish(x);
    }
    void finish(HttpResponse r)
    {
        r.headers += safety();
        if (!r.has("Content-Security-Policy")) r.with("Content-Security-Policy", "default-src 'none'; frame-ancestors 'none'");
        if (!r.has("Cache-Control")) r.with("Cache-Control", "no-store");
        if (r.closes) return sendLast(r.encoded(isHead));
        answering = true;
        socket->write(r.encoded(isHead));
    }
    void written()
    {
        if (closed || socket->bytesToWrite() > 0) return;
        if (lingering) return endSending(socket->socketDescriptor());
        if (answering) {
            answering = false;
            busy = false;
            if (!parser.isEmpty()) requestStarted = steadySeconds();
            pump();
        }
        if (device) flush();
    }
    /// Closing while the other side is still sending would make the system drop our last words, so the rest is read and thrown away first.
    void sendLast(const QByteArray &d)
    {
        lingering = true;
        socket->write(d);
        QTimer::singleShot(2000, this, [this] { cancel(); });
    }
    void handle(const HttpRequest &r)
    {
        auto x = worker->check(r);
        switch (x.kind) {
        case Decision::Kind::Reply: done(x.reply); break;
        case Decision::Kind::Hello: done(hello(x.device)); break;
        case Decision::Kind::Logout: {
            worker->auth->revoke({x.device->id});
            done(HttpResponse::json({{QStringLiteral("ok"), true}}).with("Set-Cookie", cookie({})));
            break;
        }
        case Decision::Kind::Login: login(r); break;
        case Decision::Kind::Pass:
            if (!worker->server->handler) { done(HttpResponse::error(404, QStringLiteral("Not found"))); break; }
            worker->server->handler(r, *x.device, [gate = worker->gate, self = QPointer<Client>(this)](const HttpResponse &a) { gate->post([self, a] { if (self) self->answered(a); }); });
            break;
        case Decision::Kind::Upgrade:
            try {
                const auto open = websocket::handshake(r);
                device = x.device;
                busy = false;
                lastPing = steadySeconds();
                reader.append(parser.takeRest());
                raw(open.encoded());
                worker->reportSockets();
                for (const auto &[topic, data] : std::as_const(worker->latest)) push(topic, data);
                readFrames();
            } catch (const HttpError &e) { done(HttpResponse::error(e.status, e.message)); }
            break;
        }
    }
    void login(const HttpRequest &r)
    {
        const auto o = QJsonDocument::fromJson(r.body).object();
        const auto password = o.value(QStringLiteral("password")).toString();
        if (password.isEmpty() || password.toUtf8().size() > 200) return done(HttpResponse::error(400, QStringLiteral("Send a password")));
        auto name = o.value(QStringLiteral("name")).toString();
        if (name.isEmpty()) name = QStringLiteral("Device");
        worker->passwords.start([auth = worker->auth, gate = worker->gate, self = QPointer<Client>(this), password, name, client = address] {
            const auto result = auth->login(password, name, client);
            gate->post([self, result] {
                if (!self) return;
                HttpResponse x;
                if (const auto *e = std::get_if<Auth::Entry>(&result)) {
                    x = HttpResponse::json({{QStringLiteral("role"), json::name(e->device.role)}, {QStringLiteral("token"), QString::fromLatin1(e->key)}});
                    x.with("Set-Cookie", cookie(e->key));
                } else {
                    const auto &no = std::get<Auth::Denied>(result);
                    if (no.why == Auth::Refusal::Wait) {
                        x = HttpResponse::error(429, QStringLiteral("Too many attempts. Try again in %1 seconds.").arg(no.seconds));
                        x.with("Retry-After", QByteArray::number(no.seconds));
                    } else if (no.why == Auth::Refusal::NotSet) x = HttpResponse::error(503, QStringLiteral("Remote control has no password yet"));
                    else x = HttpResponse::error(401, QStringLiteral("This code is not right"));
                }
                self->answered(x);
            });
        });
    }

    // MARK: WebSocket
    void raw(const QByteArray &d) { socket->write(d); }
    void flush()
    {
        if (closed || lingering || socket->bytesToWrite() > 0) return;
        if (!replies.isEmpty()) raw(websocket::text(replies.takeFirst()));
        else if (!waiting.isEmpty()) raw(websocket::text(waiting.takeFirst().second));
    }
    void readFrames()
    {
        try {
            while (!closed && !lingering && device) {
                const auto m = reader.next();
                if (!m) return;
                switch (m->kind) {
                case websocket::Message::Kind::Text:
                    inbox.append(m->data);
                    if (inbox.size() > 50) return closeSocket(1008);
                    work();
                    break;
                case websocket::Message::Kind::Ping: raw(websocket::frame(10, m->data)); break;
                case websocket::Message::Kind::Pong: break;
                case websocket::Message::Kind::Close: return closeSocket(1000);
                }
            }
        } catch (const websocket::ProtocolError &e) { closeSocket(e.code); }
    }
    void work()
    {
        if (busy || closed || inbox.isEmpty() || !device || !worker->server->socketHandler) return;
        busy = true;
        worker->server->socketHandler(inbox.takeFirst(), *device, [gate = worker->gate, self = QPointer<Client>(this)](const QByteArray &d) { gate->post([self, d] { if (self) self->replied(d); }); });
    }

    QTcpSocket *socket;
    NetworkServer::Worker *worker;
    HttpParser parser;
    bool busy = false, closed = false, isHead = false, keepsAlive = true, answering = false, lingering = false;
    std::optional<double> requestStarted;
    double lastReceived = steadySeconds(), lastPing = 0;
    qsizetype drained = 0;
    websocket::Reader reader;
    QList<std::pair<QByteArray, QByteArray>> waiting;
    QList<QByteArray> replies, inbox;
};

// MARK: Listening

void NetworkServer::Worker::start(const QString &address, quint16 wanted, const QStringList &names)
{
    shutDown();
    known.clear();
    for (const auto &n : names) if (!n.isEmpty()) known.append(n.toLower());
    tell({State::Kind::Starting, 0, {}});
    listener = new QTcpServer(this);
    connect(listener, &QTcpServer::newConnection, this, [this] { accept(); });
    if (!listener->listen(address.isEmpty() ? QHostAddress(QHostAddress::Any) : QHostAddress(address), wanted)) {
        QString why = listener->errorString();
        switch (listener->serverError()) {
        case QAbstractSocket::AddressInUseError: why = QStringLiteral("Port %1 is already used by another program. Choose another port.").arg(wanted); break;
        case QAbstractSocket::SocketAddressNotAvailableError: why = QStringLiteral("This network is not connected now."); break;
        case QAbstractSocket::SocketAccessError: why = QStringLiteral("The system does not allow port %1. Choose another port above 1024.").arg(wanted); break;
        default: break;
        }
        shutDown();
        return tell({State::Kind::Failed, 0, why});
    }
    port = listener->serverPort();
    tell({State::Kind::Running, port, {}});
}
void NetworkServer::Worker::shutDown()
{
    if (listener) { listener->disconnect(this); listener->close(); listener->deleteLater(); listener = nullptr; }
    for (auto *c : QList<Client *>(clients)) c->cancel();
    clients.clear();
    if (ticker) ticker->stop();
    port = 0;
    reportSockets();
}
void NetworkServer::Worker::accept()
{
    while (listener && listener->hasPendingConnections()) {
        auto *s = listener->nextPendingConnection();
        // A listener for every network also reports old addresses in the new form, ::ffff:192.168.1.5.
        bool isOld = false;
        const auto four = s->peerAddress().toIPv4Address(&isOld);
        QHostAddress a = isOld ? QHostAddress(four) : s->peerAddress();
        a.setScopeId({});
        const QString address = a.toString();
        const auto same = std::count_if(clients.begin(), clients.end(), [&](const auto *c) { return c->address == address; });
        if (clients.size() >= maxClients || same >= maxPerAddress) { s->abort(); s->deleteLater(); continue; }
        clients.append(new Client(s, address, this));
        if (!ticker) {
            ticker = new QTimer(this);
            ticker->setInterval(5000);
            connect(ticker, &QTimer::timeout, this, [this] { for (auto *c : QList<Client *>(clients)) c->tick(); if (clients.isEmpty()) ticker->stop(); });
        }
        if (!ticker->isActive()) ticker->start();
    }
}
void NetworkServer::Worker::remove(Client *c) { if (clients.removeOne(c) && c->device) { c->device.reset(); reportSockets(); } }
void NetworkServer::Worker::reportSockets()
{
    QHash<QUuid, int> r;
    for (const auto *c : std::as_const(clients)) if (c->device) ++r[c->device->id];
    if (server->socketsChanged) server->socketsChanged(r);
}
void NetworkServer::Worker::drop(const QSet<QUuid> &ids) { for (auto *c : QList<Client *>(clients)) if (c->device && ids.contains(c->device->id)) c->closeSocket(4401); }
void NetworkServer::Worker::publish(const QByteArray &topic, const QByteArray &data)
{
    const auto i = std::find_if(latest.begin(), latest.end(), [&](const auto &l) { return l.first == topic; });
    if (i != latest.end()) i->second = data; else latest.append({topic, data});
    for (auto *c : QList<Client *>(clients)) c->push(topic, data);
}

// MARK: Checks

/// A hostile page can point its own name at this computer, so names we do not know are refused. Plain addresses are safe.
bool NetworkServer::Worker::isOwn(const QByteArray &host) const
{
    QByteArray name = host, given = "80";
    if (host.startsWith('[')) {
        const auto end = host.indexOf(']');
        if (end < 0) return false;
        name = host.mid(1, end - 1);
        const auto rest = host.mid(end + 1);
        if (!rest.isEmpty() && !rest.startsWith(':')) return false;
        if (!rest.isEmpty()) given = rest.mid(1);
    } else if (const auto c = host.indexOf(':'); c >= 0) { name = host.left(c); given = host.mid(c + 1); }
    const QString n = QString::fromUtf8(name);
    return given == QByteArray::number(port) && (isAddress(n) || n == QStringLiteral("localhost") || known.contains(n));
}
Decision NetworkServer::Worker::check(const HttpRequest &r) const
{
    using K = Decision::Kind;
    const auto host = r.header("host").value_or(QByteArray()).toLower();
    if (host.isEmpty() || !isOwn(host)) return refuse(421, "Open this page by the address shown in Amvon", true);
    const auto origin = r.header("origin"), site = r.header("sec-fetch-site");
    const char *foreign = "Requests from other web pages are not accepted";
    if (origin && origin->toLower() != "http://" + host) return refuse(403, foreign, true);
    const bool isPost = r.method == QStringLiteral("POST");
    if (!isPost && r.method != QStringLiteral("GET") && r.method != QStringLiteral("HEAD")) return refuse(405, "Use GET or POST", true);
    auto page = isPost ? std::nullopt : webpages::file(r.path);
    if (site) {
        const auto s = site->toLower();
        if ((s == "cross-site" || s == "same-site") && (!page || r.header("sec-fetch-mode") != QByteArray("navigate"))) return refuse(403, foreign, true);
    }
    if (page) return {K::Reply, page->with("Content-Security-Policy", policy(host)), {}};
    // JSON cannot be sent by a form on a hostile page.
    if (isPost && r.header("content-type").value_or(QByteArray()).toLower().split(';').first().trimmed() != "application/json") return refuse(415, "Send JSON with Content-Type: application/json");

    std::optional<PairedDevice> device;
    const auto authorization = r.header("authorization");
    if (authorization) { if (authorization->toLower().startsWith("bearer ")) device = auth->device(authorization->mid(7).trimmed()); }
    else device = auth->device(r.cookies().value("amvon"));
    const auto usePost = [] { return refuse(405, "Use POST"); };
    if (r.path == QStringLiteral("/api/v1/login")) return isPost ? Decision{K::Login, {}, {}} : usePost();
    if (r.path == QStringLiteral("/api/v1/hello")) return {K::Hello, {}, device};
    if (!device) return refuse(401, "Sign in first");
    if (!authorization && (isPost || r.wantsWebSocket()) && !origin) return refuse(403, "The Origin header is missing");
    if (r.path == QStringLiteral("/api/v1/logout")) return isPost ? Decision{K::Logout, {}, device} : usePost();
    if (r.path == QStringLiteral("/api/v1/live")) return r.wantsWebSocket() ? Decision{K::Upgrade, {}, device} : refuse(400, "Open this address as a WebSocket");
    if (isPost && device->role != Role::Control) return refuse(403, "This device can only watch");
    return {K::Pass, {}, device};
}

// MARK: From other threads

NetworkServer::NetworkServer(Auth *auth) : worker(new Worker(this, auth))
{
    thread.setObjectName(QStringLiteral("amvon.network"));
    worker->moveToThread(&thread);
    auth->revoked = [gate = worker->gate, w = worker](const QSet<QUuid> &ids) { gate->post([w, ids] { w->drop(ids); }); };
    thread.start(QThread::HighPriority);
}
NetworkServer::~NetworkServer()
{
    worker->auth->revoked = nullptr;
    { const QMutexLocker l(&worker->gate->lock); worker->gate->target = nullptr; }
    worker->passwords.waitForDone();
    QMetaObject::invokeMethod(worker, [this] { stateChanged = nullptr; socketsChanged = nullptr; worker->shutDown(); }, Qt::BlockingQueuedConnection);
    thread.quit();
    thread.wait();
    delete worker;
}
void NetworkServer::start(const QString &address, quint16 port, const QStringList &names) { QMetaObject::invokeMethod(worker, [w = worker, address, port, names] { w->start(address, port, names); }); }
void NetworkServer::stop() { QMetaObject::invokeMethod(worker, [w = worker] { w->stop(); }); }
void NetworkServer::publish(const QByteArray &topic, const QByteArray &data) { QMetaObject::invokeMethod(worker, [w = worker, topic, data] { w->publish(topic, data); }); }

} // namespace amvon
