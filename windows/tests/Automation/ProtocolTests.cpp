#include "Automation/Network/Auth.h"
#include "Automation/Network/Frames.h"
#include "Automation/Network/Interfaces.h"
#include "Core/Json.h"
#include "Tests.h"
#include <QJsonDocument>

using namespace amvon;

class HttpTests : public QObject {
    Q_OBJECT
    static std::optional<HttpRequest> parse(const QByteArray &s) { HttpParser p; p.append(s); return p.next(); }
    static int status(const QByteArray &s) { try { parse(s); return 0; } catch (const HttpError &e) { return e.status; } }
private slots:
    void readsRequestsPieceByPiece()
    {
        HttpParser p;
        for (const char c : QByteArray("POST /api/v1/command?x=a%20b&y HTTP/1.1\r\nHost: a:1\r\nContent-Length: 4\r\nCookie: q=1; amvon=k\r\n\r\nbo")) { p.append(QByteArray(1, c)); QVERIFY(!p.next()); }
        p.append("dyGET / HTTP/1.1\r\n\r\n");
        const auto r = p.next();
        QVERIFY(r); QCOMPARE(r->method, "POST"); QCOMPARE(r->path, "/api/v1/command"); QCOMPARE(r->query, (QHash<QString, QString>{{"x", "a b"}, {"y", ""}})); QCOMPARE(r->body, "body"); QCOMPARE(r->cookies().value("amvon"), "k");
        const auto next = p.next(); QVERIFY(next); QCOMPARE(next->path, "/"); QVERIFY(p.isEmpty());
    }
    void encodedSlashDoesNotAddALevel() { QCOMPARE(parse("GET /api/v1/..%2F..%2Fetc HTTP/1.1\r\n\r\n")->segments(), (QStringList{"api", "v1", "../../etc"})); }
    void refusesAmbiguousRequests()
    {
        for (const char *s : {"hello\r\n\r\n", "GET  / HTTP/1.1\r\n\r\n", "get / HTTP/1.1\r\n\r\n", "GET http://x/ HTTP/1.1\r\n\r\n", "GET / HTTP/1.1\r\nBad header\r\n\r\n", "GET / HTTP/1.1\r\nA b: c\r\n\r\n", "GET / HTTP/1.1\r\nHost: a\r\nHost: b\r\n\r\n",
                              "GET / HTTP/1.1\r\nContent-Length: 1\r\nContent-Length: 2\r\n\r\n", "GET / HTTP/1.1\r\nContent-Length: -1\r\n\r\n", "GET / HTTP/1.1\r\nContent-Length: +1\r\n\r\n", "GET / HTTP/1.1\r\nA: b\nC: d\r\n\r\n", "GET / HTTP/1.1\r\n folded: x\r\n\r\n",
                              "GET / HTTP/1.1\r\nA: \xff\xfe\r\n\r\n", "GET //x HTTP/1.1\r\n\r\n", "\r\n\r\n"})
            QVERIFY2(status(s) == 400, s);
        QCOMPARE(status(QByteArray("GET / HTTP/1.1\r\nA: b\0c\r\n\r\n", 28)), 400);
    }
    void hasLimits()
    {
        QCOMPARE(status("GET / HTTP/1.1\r\nA: " + QByteArray(20000, 'x')), 431);
        QCOMPARE(status("GET / HTTP/1.1\r\n" + QByteArray("A: b\r\n").repeated(100) + "\r\n"), 431);
        QCOMPARE(status("GET /" + QByteArray(3000, 'x') + " HTTP/1.1\r\n\r\n"), 414);
        QCOMPARE(status("POST / HTTP/1.1\r\nContent-Length: 70000\r\n\r\n"), 413);
        QCOMPARE(status("POST / HTTP/1.1\r\nContent-Length: 99999999999999999999999\r\n\r\n"), 413);
        QCOMPARE(status("POST / HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n"), 501);
        QCOMPARE(status("GET / HTTP/2.0\r\n\r\n"), 505);
    }
    void badPercentsAreNotGuessedAt()
    {
        QCOMPARE(parse("GET /%zz/%c3 HTTP/1.1\r\n\r\n")->segments(), (QStringList{"%zz", "%c3"}));
        QCOMPARE(parse("GET /?q=%f0%9f%98%80&r=%c3&s=a+b HTTP/1.1\r\n\r\n")->query, (QHash<QString, QString>{{"q", QString::fromUtf8("😀")}, {"r", ""}, {"s", "a b"}}));
    }
    void writesAnswers()
    {
        auto r = HttpResponse::json({{"b", "a/b"}, {"a", 1}});
        QCOMPARE(r.encoded(), "HTTP/1.1 200 OK\r\nContent-Type: application/json; charset=utf-8\r\nContent-Length: 17\r\nConnection: keep-alive\r\n\r\n{\"a\":1,\"b\":\"a/b\"}");
        QVERIFY(r.encoded(true).endsWith("keep-alive\r\n\r\n"));
        r.status = 304; r.body.clear(); QVERIFY(!r.encoded().contains("Content-Length"));
    }
    void knowsAddressesFromNames()
    {
        for (const char *a : {"127.0.0.1", "192.168.1.9", "::1", "fe80::1"}) QVERIFY2(isAddress(a), a);
        for (const char *a : {"1", "127.1", "0x7f000001", "a.b.c.d", "studio.local", "", "127.0.0.1.evil.example"}) QVERIFY2(!isAddress(a), a);
        const auto all = NetworkPlace::all(); QVERIFY(!all.isEmpty()); QVERIFY(all.last().isLocal()); QCOMPARE(all.last().address, "127.0.0.1"); QVERIFY(NetworkPlace::localName().endsWith(".local"));
    }
};
AMVON_TEST(HttpTests)

class FrameTests : public QObject {
    Q_OBJECT
    using M = websocket::Message; using K = M::Kind;
    static QByteArray masked(int op, const QByteArray &d, bool final = true)
    {
        const char key[] = {7, 8, 9, 10};
        QByteArray f(1, char((final ? 0x80 : 0) | op));
        if (d.size() < 126) f.append(char(0x80 | d.size())); else { f.append(char(0x80 | 126)); f.append(char(d.size() >> 8)); f.append(char(d.size() & 255)); }
        f.append(key, 4);
        for (qsizetype i = 0; i < d.size(); ++i) f.append(char(d[i] ^ key[i & 3]));
        return f;
    }
    static int code(const QByteArray &d) { websocket::Reader r; r.append(d); try { r.next(); return 0; } catch (const websocket::ProtocolError &e) { return e.code; } }
private slots:
    void answersTheExampleFromTheStandard() { QCOMPARE(websocket::accept("dGhlIHNhbXBsZSBub25jZQ=="), "s3pPLMBiTxaQ9kYGzzhZRbK+xOo="); }
    void joinsPiecesAroundAPing()
    {
        websocket::Reader r; QList<M> got;
        for (const char c : masked(1, "Hel", false) + masked(9, "p") + masked(0, "lo") + masked(1, QByteArray(300, 'x'))) { r.append(QByteArray(1, c)); while (const auto m = r.next()) got.append(*m); }
        QCOMPARE(got.size(), 3); QCOMPARE(got[0], (M{K::Ping, "p"})); QCOMPARE(got[1], (M{K::Text, "Hello"})); QCOMPARE(got[2], (M{K::Text, QByteArray(300, 'x')}));
    }
    void refusesBadFrames()
    {
        QCOMPARE(code(QByteArray("\x81\x01" "A", 3)), 1002); // not masked
        QCOMPARE(code(masked(0, {})), 1002); QCOMPARE(code(masked(2, "\1")), 1003); QCOMPARE(code(masked(1, "\xff\xfe")), 1007); QCOMPARE(code(masked(9, {}, false)), 1002); QCOMPARE(code(masked(3, {})), 1002);
        QCOMPARE(code(QByteArray("\x81\xff\0\0\0\0\0\2\0\0\1\2\3\4", 14)), 1009); QCOMPARE(code(QByteArray("\x81\xff\xff\xff\xff\xff\xff\xff\xff\xff\1\2\3\4", 14)), 1009); QCOMPARE(code(QByteArray("\xc1\x80\0\0\0\0", 6)), 1002);
    }
    void writesFramesOfEverySize()
    {
        QCOMPARE(websocket::text("ab"), QByteArray("\x81\x02" "ab")); QCOMPARE(websocket::text(QByteArray(200, 'a')).left(4), QByteArray("\x81\x7e\x00\xc8", 4)); QCOMPARE(websocket::text(QByteArray(70000, 'a')).left(10), QByteArray("\x81\x7f\0\0\0\0\0\1\x11\x70", 10)); QCOMPARE(websocket::close(4401), QByteArray("\x88\x02\x11\x31"));
    }
};
AMVON_TEST(FrameTests)

class AuthTests : public QObject {
    Q_OBJECT
    double time = 1800000000;
    static AccessRecord record() { AccessRecord r; r.control = StoredSecret("ABCD-2345", true, 1000); r.view = StoredSecret("Only watch", false, 1000); return r; }
    std::unique_ptr<Auth> make() { time = 1800000000; return std::make_unique<Auth>(record(), [this] { return time; }); }
    static Auth::Entry entry(const Auth::Login &l) { return std::get<Auth::Entry>(l); }
    /// -1 for a wrong password, seconds to wait, 0 for success.
    static int refused(const Auth::Login &l) { const auto *d = std::get_if<Auth::Denied>(&l); return !d ? 0 : d->why == Auth::Refusal::Wrong ? -1 : d->seconds; }
private slots:
    void givesTheRightRole()
    {
        const auto a = make();
        QCOMPARE(entry(a->login(" abcd 2345", "Phone", "1")).device.role, Role::Control);
        const auto v = entry(a->login("Only watch", "Tablet\nx", "1"));
        QCOMPARE(v.device.role, Role::View); QCOMPARE(a->device(v.key)->name, "Tabletx"); QCOMPARE(v.key.size(), 43);
        QVERIFY(!a->device(v.key + 'x')); QVERIFY(!a->device({})); QVERIFY(!a->device(QByteArray(43, 'A'))); QCOMPARE(refused(a->login("only watch", "", "1")), -1);
    }
    void keepsNoSecretOnDisk()
    {
        const auto a = make(); const auto k = entry(a->login("ABCD2345", "Phone", "1")).key;
        const auto saved = QJsonDocument(json::write(a->snapshot()).toObject()).toJson();
        QVERIFY(!saved.contains("ABCD")); QVERIFY(!saved.contains(k)); QVERIFY(!saved.contains("Only watch")); QVERIFY(StoredSecret("same", false, 1000).hash != StoredSecret("same", false, 1000).hash);
        AccessRecord back; QVERIFY(json::read(json::write(a->snapshot()), back)); QCOMPARE(back.control, a->snapshot().control); QCOMPARE(back.devices.size(), 1); QVERIFY(std::abs(back.devices[0].created.seconds - 1800000000) < 0.001);
    }
    void keepsTheFormOfTheMac()
    {
        // Known answer of RFC 7914, section 11: PBKDF2-HMAC-SHA-256 ("passwd", "salt", 1 round).
        StoredSecret s; s.iterations = 1; s.salt = "salt"; s.hash = QByteArray::fromHex("55ac046e56e3089fec1691c22544b605f94185216dde0465e68b9d57c20dacbc");
        QVERIFY(s.matches("passwd")); QVERIFY(!s.matches("Passwd"));
        const QJsonObject device{{"id", "0B7E3C54-6E4B-4B43-8F4E-0C6B8E3B1A11"}, {"name", "Phone"}, {"role", "control"}, {"keyHash", "AAEC"}, {"created", 0}, {"lastSeen", 86400.5}};
        PairedDevice d; QVERIFY(json::read(QJsonValue(device), d)); QCOMPARE(d.created.seconds, 978307200.0); QCOMPARE(d.lastSeen.seconds, 978393600.5); QCOMPARE(d.keyHash, QByteArray("\0\1\2", 3)); QCOMPARE(json::write(d).toObject(), device);
    }
    void slowsDownGuessing()
    {
        const auto a = make();
        for (int i = 0; i < 5; ++i) QCOMPARE(refused(a->login("x", "", "bad")), -1);
        QCOMPARE(refused(a->login("ABCD2345", "", "bad")), 30); QCOMPARE(refused(a->login("ABCD2345", "", "good")), 0);
        time += 31; QCOMPARE(refused(a->login("x", "", "bad")), -1); QCOMPARE(refused(a->login("ABCD2345", "", "bad")), 60);
        time += 61; QCOMPARE(refused(a->login("ABCD2345", "", "bad")), 0);
    }
    void manyAddressesShareOneLimit()
    {
        const auto a = make(); int waits = 0;
        for (int i = 0; i < 80; ++i) if (refused(a->login("x", "", QString::number(i))) > 0) ++waits;
        QCOMPARE(waits, 20);
    }
    void devicesExpireAndCanBeForgotten()
    {
        const auto a = make(); const auto one = entry(a->login("ABCD2345", "1", "1")), two = entry(a->login("ABCD2345", "2", "1"));
        QSet<QUuid> gone; a->revoked = [&](const auto &ids) { gone = ids; };
        a->revoke({one.device.id}); QVERIFY(!a->device(one.key)); QVERIFY(a->device(two.key)); QCOMPARE(gone, QSet{one.device.id});
        time += 29 * 86400; QVERIFY(a->device(two.key)); // a visit extends it
        time += 29 * 86400; QVERIFY(a->device(two.key)); time += 31 * 86400; QVERIFY(!a->device(two.key));
    }
    void keepsOnlySoManyDevices() { const auto a = make(); for (int i = 0; i < 65; ++i) { a->issue(Role::View, QString::number(i)); time += 1; } const auto d = a->snapshot().devices; QCOMPARE(d.size(), 60); QCOMPARE(d.first().name, "5"); }
    void comparesInFull() { QVERIFY(constantTimeEqual("ab", "ab")); QVERIFY(!constantTimeEqual("ab", "ac")); QVERIFY(!constantTimeEqual("a", "ab")); }
    void codesAreRandomAndReadable()
    {
        QSet<QString> all;
        for (int i = 0; i < 200; ++i) { const auto c = StoredSecret::newCode(); all.insert(c); QCOMPARE(c.size(), 9); for (const QChar x : QStringLiteral("O01IL")) QVERIFY(!c.contains(x)); }
        QCOMPARE(all.size(), 200);
    }
    void checkingAPasswordTakesAMomentOnly() { QElapsedTimer t; t.start(); StoredSecret("ABCD-2345", true); qInfo("one password: %lld ms", t.elapsed()); QVERIFY(t.elapsed() < 3000); }
};
AMVON_TEST(AuthTests)
#include "ProtocolTests.moc"
