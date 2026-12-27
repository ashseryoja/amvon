#include "BibleSite.h"
#include "BibleBooks.h"
#include "BibleFiles.h"
#include <QDeadlineTimer>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QNetworkAccessManager>
#include <QNetworkProxyFactory>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSet>
#include <QThreadPool>
#include <QTimer>
#include <algorithm>

using namespace Qt::StringLiterals;

namespace amvon {

using K = Failure::Kind;

BibleSite::BibleSite(const QString &typed, const Get &g) : get(g ? g : Get(web::get))
{
    const QString t = typed.trimmed();
    QUrl u(t.contains(u"://"_s) ? t : u"https://"_s + t, QUrl::TolerantMode);
    if (!u.isValid() || !u.host().contains(u'.') || !u.userInfo().isEmpty()) throw Failure(K::SiteAddress);
    if (u.scheme() != u"https") throw Failure(K::SiteNotSecure);
    u.setQuery(QString());
    u.setFragment(QString());
    QString path = u.path();
    if (path.endsWith(u"/index.html")) path.chop(10);
    if (!path.endsWith(u'/')) path += u'/';
    u.setPath(path);
    address = QUrl(u.toString(QUrl::RemoveQuery | QUrl::RemoveFragment));
}

// MARK: The whole download
SiteText BibleSite::fetch(const ProgressReport &progress, const StopSign &sign) const
{
    const QDeadlineTimer end(300000);
    tell(progress, u"Looking at "_s + host());
    const QString page = QString::fromUtf8(file({}, 2 << 20, sign));
    const Index list = index(file(u"data/index.js"_s, 1 << 20, sign), host());
    // Chapters, a few files at a time.
    const qint64 count = list.books.size();
    tell(progress, u"Reading the books"_s, 0, count);
    QList<QList<QStringList>> texts(count);
    {
        QMutex lock;
        std::exception_ptr error;
        qint64 done = 0;
        QThreadPool few;
        few.setMaxThreadCount(6);
        for (qsizetype i = 0; i < count; ++i) few.start([&, i] {
            { QMutexLocker l(&lock); if (error) return; }
            try {
                sign.check();
                const auto &b = list.books[i];
                const auto c = chapters(file(u"data/json/b%1.json"_s.arg(b.number, 2, 10, QChar(u'0')), 5 << 20, sign), b);
                if (end.hasExpired()) throw Failure(K::SiteUnreachable, u"It answers too slowly."_s);
                QMutexLocker l(&lock);
                texts[i] = c;
                tell(progress, u"Reading the books"_s, ++done, count);
            } catch (...) { QMutexLocker l(&lock); if (!error) error = std::current_exception(); }
        });
        few.waitForDone();
        if (error) std::rethrow_exception(error);
    }
    const bool isHome = address.toString() == home() + u'/';
    SiteText out;
    Bible &published = out.published;
    published.name = title(page);
    if (published.name.isEmpty()) published.name = host();
    if (isHome) { published.name = u"Armenian Bible"_s; published.abbreviation = u"ARM"_s; }
    for (qsizetype i = 0; i < count; ++i) {
        Bible::Book b{BibleBook::number(list.books[i].number)->code, BibleCollector::clean(list.books[i].name), {}};
        for (const auto &c : texts[i]) { Bible::Chapter x; for (const auto &v : c) x.append(Bible::Verse(int(x.size()) + 1, v)); b.chapters.append(x); }
        published.books.append(b);
    }
    published = biblefile::finished(published);
    out.bible = published;
    QString id = project(page);
    if (id.isEmpty() && isHome) id = u"bible-propresenter"_s;
    if (id.isEmpty()) return out;
    tell(progress, u"Reading corrections"_s);
    corrections(id, out, sign);
    return out;
}
QByteArray BibleSite::file(const QString &path, qint64 limit, const StopSign &sign) const
{
    sign.check();
    const Answer a = get(path.isEmpty() ? address : address.resolved(QUrl(path)), limit, sign);
    sign.check();
    if (a.status == 404) throw path.isEmpty() || path.endsWith(u"index.js") ? Failure(K::SiteNotABible, host()) : Failure(K::SiteIncomplete, path + u" is missing"_s);
    if (a.status != 200) throw Failure(K::SiteUnreachable, u"It answered with error %1."_s.arg(a.status));
    return a.data;
}

// MARK: Files of the website
BibleSite::Index BibleSite::index(const QByteArray &d, const QString &host)
{
    const Failure none(K::SiteNotABible, host);
    const QByteArray mark("AB.index");
    qsizetype from = d.lastIndexOf(mark);
    if (from < 0) throw none;
    from += mark.size();
    while (from < d.size() && (d[from] == '=' || QChar::isSpace(uchar(d[from])))) ++from;
    if (from >= d.size() || d[from] != '{') throw none;
    int depth = 0;
    bool quoted = false, escaped = false;
    qsizetype end = -1;
    for (qsizetype i = from; i < d.size() && end < 0; ++i) {
        const char c = d[i];
        if (quoted) { if (escaped) escaped = false; else if (c == '\\') escaped = true; else if (c == '"') quoted = false; continue; }
        if (c == '"') quoted = true; else if (c == '{') ++depth; else if (c == '}' && --depth == 0) end = i + 1;
    }
    const auto json = end < 0 ? QJsonDocument() : QJsonDocument::fromJson(d.mid(from, end - from));
    if (!json.isObject() || !json[u"books"].isArray()) throw none;
    Index out;
    for (const auto &x : json[u"books"].toArray()) {
        if (!x[u"i"].isDouble() || !x[u"vs"].isArray()) throw none;
        Index::Book b;
        b.number = x[u"i"].toInt();
        b.name = x[u"hy"].isString() ? x[u"hy"].toString() : x[u"ru"].toString();
        for (const auto &v : x[u"vs"].toArray()) { if (!v.isDouble()) throw none; b.verses.append(v.toInt()); }
        out.books.append(b);
    }
    std::stable_sort(out.books.begin(), out.books.end(), [](const auto &a, const auto &b) { return a.number < b.number; });
    bool isWhole = out.books.size() == 66;
    for (int i = 0; isWhole && i < 66; ++i) isWhole = out.books[i].number == i + 1;
    if (!isWhole) throw Failure(K::SiteIncomplete, u"the website lists %1 books instead of 66"_s.arg(out.books.size()));
    for (const auto &b : out.books) if (b.verses.isEmpty() || b.verses.size() > 150 || std::any_of(b.verses.begin(), b.verses.end(), [](int n) { return n < 1 || n > 250; })) throw Failure(K::SiteIncomplete, u"the list of chapters is damaged"_s);
    return out;
}
QList<QStringList> BibleSite::chapters(const QByteArray &d, const Index::Book &b)
{
    const auto *book = BibleBook::number(b.number);
    const QString name = book ? book->english[0] : QString::number(b.number);
    const auto json = QJsonDocument::fromJson(d);
    const Failure damaged(K::SiteIncomplete, name + u" is damaged"_s);
    if (!json.isArray()) throw damaged;
    QList<QStringList> out;
    for (const auto &c : json.array()) {
        if (!c.isArray()) throw damaged;
        QStringList l;
        for (const auto &v : c.toArray()) { if (!v.isString()) throw damaged; l.append(BibleCollector::clean(v.toString())); }
        out.append(l);
    }
    if (out.size() != b.verses.size()) throw Failure(K::SiteIncomplete, u"%1 has %2 chapters instead of %3"_s.arg(name).arg(out.size()).arg(b.verses.size()));
    for (qsizetype i = 0; i < out.size(); ++i)
        if (out[i].size() != b.verses[i] || std::any_of(out[i].begin(), out[i].end(), [](const QString &v) { return v.isEmpty() || v.size() > 5000; })) throw Failure(K::SiteIncomplete, u"verses are missing in %1 %2"_s.arg(name).arg(i + 1));
    return out;
}
QString BibleSite::project(const QString &page)
{
    static const QRegularExpression block(u"firebase\\s*:\\s*\\{"_s), id(u"projectId[\"']?\\s*:\\s*[\"']([a-z][a-z0-9-]{3,40})[\"']"_s);
    const auto m = block.match(page);
    return m.hasMatch() ? id.match(page.mid(m.capturedEnd(), 3000)).captured(1) : QString();
}
QString BibleSite::title(const QString &page)
{
    static const QRegularExpression r(u"<title>([^<]{1,200})"_s, QRegularExpression::CaseInsensitiveOption);
    const QString t = BibleCollector::clean(r.match(page).captured(1));
    return t.contains(u'&') ? QString() : t.left(80);
}

// MARK: Corrections of readers, kept in a public database
void BibleSite::corrections(const QString &project, SiteText &out, const StopSign &sign) const
{
    const QString base = u"https://firestore.googleapis.com/v1/projects/"_s + project + u"/databases/(default)/documents/"_s;
    auto read = [&](const QString &path, const QList<std::pair<QString, QString>> &query) {
        QByteArray q;
        for (const auto &[k, v] : query) q += (q.isEmpty() ? "" : "&") + k.toLatin1() + '=' + QUrl::toPercentEncoding(v);
        sign.check();
        const Answer a = get(QUrl::fromEncoded((base + path).toUtf8() + '?' + q, QUrl::StrictMode), 12 << 20, sign);
        sign.check();
        return a;
    };
    QString token;
    int pages = 0;
    do {
        // Only the verses are asked for: who made a correction is none of our business.
        QList<std::pair<QString, QString>> q{{u"pageSize"_s, u"300"_s}, {u"mask.fieldPaths"_s, u"v"_s}};
        if (!token.isEmpty()) q.append({u"pageToken"_s, token});
        const Answer a = read(u"chapters"_s, q);
        const auto p = QJsonDocument::fromJson(a.data);
        if (a.status != 200 || !p.isObject()) throw Failure(K::SiteIncomplete, u"the corrections of readers could not be read"_s);
        for (const auto &d : p[u"documents"].toArray()) {
            std::optional<QList<std::optional<QString>>> verses;
            if (const auto v = d[u"fields"][u"v"][u"arrayValue"]; v.isObject()) { verses.emplace(); for (const auto &x : v[u"values"].toArray()) verses->append(x[u"stringValue"].isString() ? std::optional(x[u"stringValue"].toString()) : std::nullopt); }
            if (!apply(d[u"name"].toString().split(u'/').last(), verses, out.bible)) ++out.ignored;
        }
        token = p[u"nextPageToken"].toString();
        if (++pages > 20) throw Failure(K::SiteTooLarge);
    } while (!token.isEmpty());
    const Answer m = read(u"meta/site"_s, {{u"mask.fieldPaths"_s, u"bookNames"_s}});
    if (m.status == 404) return;
    const auto d = QJsonDocument::fromJson(m.data);
    if (m.status != 200 || !d.isObject()) throw Failure(K::SiteIncomplete, u"the names of the books could not be read"_s);
    const auto names = d[u"fields"][u"bookNames"][u"mapValue"][u"fields"].toObject();
    for (auto i = names.begin(); i != names.end(); ++i) {
        const auto *b = BibleBook::number(i.key().toInt());
        const QString t = BibleCollector::clean(i.value().toObject()[u"stringValue"].toString());
        const auto at = std::find_if(out.bible.books.begin(), out.bible.books.end(), [&](const auto &x) { return b && x.code == b->code; });
        if (at == out.bible.books.end() || t.isEmpty() || t.size() > 80) { ++out.ignored; continue; }
        at->name = t;
    }
}
bool BibleSite::apply(const QString &id, const std::optional<QList<std::optional<QString>>> &verses, Bible &b)
{
    const auto n = id.split(u'_');
    bool isBook = false, isChapter = false;
    const int book = n[0].toInt(&isBook), chapter = n.size() == 2 ? n[1].toInt(&isChapter) : 0;
    const auto *k = isBook && isChapter ? BibleBook::number(book) : nullptr;
    if (!k) return false;
    const auto at = std::find_if(b.books.begin(), b.books.end(), [&](const auto &x) { return x.code == k->code; });
    if (at == b.books.end() || chapter < 1 || chapter > at->chapters.size()) return false;
    if (!verses) return true;
    if (verses->isEmpty() || verses->size() > 250) return false;
    Bible::Chapter out;
    for (const auto &v : *verses) {
        const QString t = v ? BibleCollector::clean(*v) : QString();
        if (t.isEmpty() || t.size() > 5000) return false;
        out.append(Bible::Verse(int(out.size()) + 1, t));
    }
    at->chapters[chapter - 1] = out;
    return true;
}

// MARK: Comparing
BibleChanges::BibleChanges(const Bible &a, const Bible &b)
{
    QStringList codes;
    for (const auto &x : a.books) codes.append(x.code);
    for (const auto &x : b.books) if (!a.book(x.code)) codes.append(x.code);
    for (const auto &code : std::as_const(codes)) {
        const auto *x = a.book(code), *y = b.book(code);
        const QString name = y ? y->name : x->name;
        if (x && y && x->name != y->name) names.append({code, 0, 0, u"Name of the book"_s, x->name, y->name});
        for (int c = 1; c <= qMax(x ? x->chapters.size() : 0, y ? y->chapters.size() : 0); ++c) {
            const auto old = x ? x->chapter(c) : Bible::Chapter(), now = y ? y->chapter(c) : Bible::Chapter();
            if (old == now) continue;
            QMap<int, std::pair<const Bible::Verse *, const Bible::Verse *>> all;
            for (const auto &v : old) if (!all[v.number].first) all[v.number].first = &v;
            for (const auto &v : now) if (!all[v.number].second) all[v.number].second = &v;
            for (auto i = all.cbegin(); i != all.cend(); ++i) {
                const auto [o, n] = i.value();
                if (o && n && *o == *n) continue;
                verses.append({code, c, i.key(), u"%1 %2:%3"_s.arg(name).arg(c).arg(i.key()), o ? std::optional(o->text) : std::nullopt, n ? std::optional(n->text) : std::nullopt});
            }
        }
    }
}
int BibleChanges::chapters() const { QSet<std::pair<QString, int>> all; for (const auto &v : verses) all.insert({v.book, v.chapter}); return int(all.size()); }
WordDifference::WordDifference(const QString &a, const QString &b)
{
    const auto x = a.split(u' '), y = b.split(u' ');
    const qsizetype most = qMin(x.size(), y.size());
    qsizetype i = 0, j = 0;
    while (i < most && x[i] == y[i]) ++i;
    while (j < most - i && x[x.size() - 1 - j] == y[y.size() - 1 - j]) ++j;
    auto cut = [&](const QStringList &w) {
        Parts p{w.first(i).join(u' '), w.mid(i, w.size() - j - i).join(u' '), w.last(j).join(u' ')};
        if (!p.start.isEmpty() && !(p.middle.isEmpty() && p.end.isEmpty())) p.start += u' ';
        if (!p.middle.isEmpty() && !p.end.isEmpty()) p.middle += u' ';
        return p;
    };
    before = cut(x);
    after = cut(y);
}

// MARK: The network
BibleSite::Answer web::get(const QUrl &u, qint64 limit, const StopSign &sign)
{
    if (u.scheme() != u"https") throw Failure(K::SiteNotSecure);
    QNetworkAccessManager net;
    net.setProxyFactory(nullptr);
    QNetworkRequest q(u);
    q.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    q.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    q.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    q.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    q.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    q.setAttribute(QNetworkRequest::AuthenticationReuseAttribute, QNetworkRequest::Manual);
    q.setMaximumRedirectsAllowed(5);
    q.setTransferTimeout(20000);
    q.setHeader(QNetworkRequest::UserAgentHeader, u"Amvon"_s);
    q.setRawHeader("Accept-Language", "en");
    const std::unique_ptr<QNetworkReply> r(net.get(q));
    QEventLoop loop;
    QByteArray data;
    bool isTooLarge = false;
    auto take = [&] {
        if (r->header(QNetworkRequest::ContentLengthHeader).toLongLong() > limit) isTooLarge = true;
        if (!isTooLarge) data += r->read(limit + 1 - data.size());
        if (data.size() > limit) isTooLarge = true;
        if (isTooLarge) r->abort();
    };
    QObject::connect(r.get(), &QNetworkReply::readyRead, &loop, take);
    QObject::connect(r.get(), &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QTimer look, end;
    QObject::connect(&look, &QTimer::timeout, &loop, [&] { if (sign.isOn()) r->abort(); });
    QObject::connect(&end, &QTimer::timeout, &loop, [&] { r->abort(); });
    look.start(100);
    end.setSingleShot(true);
    end.start(120000);
    if (!r->isFinished()) loop.exec();
    sign.check();
    if (!isTooLarge && r->isOpen() && r->bytesAvailable()) take();
    if (isTooLarge) throw Failure(K::SiteTooLarge);
    if (r->error() == QNetworkReply::InsecureRedirectError) throw Failure(K::SiteNotSecure);
    const int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (r->error() != QNetworkReply::NoError && (status < 400 || r->error() == QNetworkReply::OperationCanceledError || r->error() == QNetworkReply::TimeoutError))
        throw Failure(K::SiteUnreachable, r->error() == QNetworkReply::OperationCanceledError || r->error() == QNetworkReply::TimeoutError ? u"It answers too slowly."_s : r->errorString());
    return {status, data};
}

} // namespace amvon
