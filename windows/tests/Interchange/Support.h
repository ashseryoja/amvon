#pragma once
#include "Interchange/Bible/Bible.h"
#include "Interchange/Bible/BibleBooks.h"
#include "Interchange/Bible/BibleSite.h"
#include "Interchange/DeckBuilder.h"
#include "Interchange/Work.h"
#include "Interchange/Zip.h"
#include "Tests.h"
#include <QBuffer>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QUrlQuery>
#include <thread>

// Neutral text in place of songs and translations: nothing here is taken from a real one.

namespace amvon::tests {

/// A picture of one colour, encoded.
inline QByteArray png(int w = 64, int h = 36, const QColor &c = QColor(48, 176, 199), const char *format = "PNG")
{
    QImage i(w, h, QImage::Format_RGB32);
    i.fill(c);
    QByteArray d;
    QBuffer b(&d);
    b.open(QIODevice::WriteOnly);
    if (!i.save(&b, format)) qFatal("test picture");
    return d;
}
/// A folder that disappears with the test.
class Scratch {
    QTemporaryDir dir;
    QString root;
public:
    /// In a folder that goes away with it, or in a given one that stays.
    explicit Scratch(const QString &root = {}) : root(root.isEmpty() ? dir.path() : root) {}
    QString operator()(const QString &name = {}) const { return name.isEmpty() ? root : root + u'/' + name; }
    QString write(const QString &name, const QByteArray &data) const
    {
        const QString p = (*this)(name);
        QDir().mkpath(QFileInfo(p).absolutePath());
        QFile f(p);
        if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size()) qFatal("scratch file");
        return p;
    }
    QString write(const QString &name, const QString &text) const { return write(name, text.toUtf8()); }
    QString write(const QString &name, const char16_t *text) const { return write(name, QString::fromUtf16(text).toUtf8()); }
    QString picture(const QString &name, int w = 64, int h = 36, const QColor &c = QColor(48, 176, 199)) const { return write(name, png(w, h, c)); }
    QStringList files(const QString &folder = {}) const { return QDir((*this)(folder)).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot, QDir::Name); }
};
inline QByteArray content(const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }

/// What a failing call says went wrong; nothing if it works.
template<class F> std::optional<Failure> failure(F f) { try { f(); } catch (const Failure &e) { return e; } return std::nullopt; }

/// Path, size, date and content of every file, to prove that a folder was not touched.
inline QMap<QString, QByteArray> fingerprint(const QString &root)
{
    QMap<QString, QByteArray> out;
    for (QDirIterator i(root, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories); i.hasNext();) {
        const QFileInfo f = i.nextFileInfo();
        out[f.filePath()] = QByteArray::number(f.lastModified().toMSecsSinceEpoch()) + QCryptographicHash::hash(content(f.filePath()), QCryptographicHash::Sha1);
    }
    return out;
}
/// Runs something the way the program does: away from the main thread.
template<class F> auto elsewhere(F f)
{
    std::exception_ptr error;
    std::optional<std::invoke_result_t<F>> out;
    std::thread([&] { try { out.emplace(f()); } catch (...) { error = std::current_exception(); } }).join();
    if (error) std::rethrow_exception(error);
    return std::move(*out);
}

struct FakeBible {
    static Bible psalms(const QHash<int, int> &counts, const QString &language = QStringLiteral("en"))
    {
        Bible b;
        b.name = QStringLiteral("Psalms");
        b.language = language;
        Bible::Book x{QStringLiteral("PSA"), language == u"ru" ? QStringLiteral("Псалом") : QStringLiteral("Psalm"), {}};
        for (int c = 1; c <= 150; ++c) { Bible::Chapter v; for (int n = 1; n <= counts.value(c, 12); ++n) v.append({n, QStringLiteral("p%1v%2").arg(c).arg(n)}); x.chapters.append(v); }
        b.books.append(x);
        return b;
    }
    static Bible john()
    {
        Bible b;
        b.name = QStringLiteral("Garden Text");
        b.abbreviation = QStringLiteral("GT");
        b.language = QStringLiteral("en");
        Bible::Chapter third, fourth, jude;
        for (int n = 1; n <= 20; ++n) third.append({n, QStringLiteral("Verse number %1 speaks of the river.").arg(n)});
        for (int n = 1; n <= 5; ++n) fourth.append({n, QStringLiteral("Fourth chapter, line %1.").arg(n)});
        for (int n = 1; n <= 25; ++n) jude.append({n, QStringLiteral("Line %1").arg(n)});
        b.books.append({QStringLiteral("GEN"), QStringLiteral("Genesis"), {{{1, QStringLiteral("The garden was quiet.")}, {2, QStringLiteral("A river ran through it, and trees grew on both sides of the water.")}}}});
        b.books.append({QStringLiteral("JHN"), QStringLiteral("John"), {{{1, QStringLiteral("one one")}}, {{1, QStringLiteral("two one")}}, third, fourth}});
        b.books.append({QStringLiteral("JUD"), QStringLiteral("Jude"), {jude}});
        return b;
    }
    /// One line for each of the 66 books, called by their Armenian names.
    static Bible armenian()
    {
        Bible b;
        b.name = QStringLiteral("Names");
        b.abbreviation = QStringLiteral("N");
        b.language = QStringLiteral("hy");
        for (int i = 1; i <= 66; ++i) { const auto &k = *BibleBook::number(i); b.books.append({k.code, k.armenian[k.code == u"DEU" ? 2 : 0], {{{1, QStringLiteral("ա")}}}}); }
        return b;
    }
    static Bible one(const QStringList &verses)
    {
        Bible b;
        b.name = QStringLiteral("x");
        Bible::Chapter c;
        for (const auto &v : verses) c.append({int(c.size()) + 1, v});
        b.books.append({QStringLiteral("GEN"), QStringLiteral("G"), {c}});
        return b;
    }
};

/// A website held in memory.
struct FakeSite {
    QHash<QString, QByteArray> files;
    static QString database() { return QStringLiteral("firestore.googleapis.com/v1/projects/garden-project/databases/(default)/documents/"); }
    explicit FakeSite(const QString &address = QStringLiteral("garden.example/"))
    {
        files[address] = "<html><title>Garden Text</title><script>window.AB = { config: { firebase: { app: { apiKey: 'x', projectId: 'garden-project' } } } };</script>";
        QByteArray index = "window.AB=window.AB||{};AB.index={\"version\":\"a}\\\"b\",\"books\":[";
        for (int i = 1; i <= 66; ++i) {
            const QList<int> v = i == 19 ? QList<int>{2, 3} : QList<int>{2};
            const QByteArray n = QByteArray::number(i);
            index += QByteArray(i > 1 ? "," : "") + "{\"i\":" + n + ",\"hy\":\"Book " + n + "\",\"ru\":\"\xD0\x9A\",\"ab\":\"K\",\"ot\":1,\"vs\":[" + (i == 19 ? "2,3" : "2") + "]}";
            QByteArray text = "[";
            for (int c = 0; c < v.size(); ++c) { text += c ? ",[" : "["; for (int k = 1; k <= v[c]; ++k) text += QByteArray(k > 1 ? "," : "") + "\"Book " + n + " chapter " + QByteArray::number(c + 1) + " line " + QByteArray::number(k) + "\""; text += "]"; }
            files[address + QStringLiteral("data/json/b%1.json").arg(i, 2, 10, QLatin1Char('0'))] = text + "]";
        }
        files[address + QStringLiteral("data/index.js")] = index + "],\"notes\":{}};\n";
        files[database() + QStringLiteral("chapters")] = "{}";
    }
    static QString record(const QString &id, const std::optional<QStringList> &v)
    {
        QStringList l;
        for (const auto &x : v.value_or(QStringList())) l.append(QStringLiteral("{\"stringValue\":\"") + x + QStringLiteral("\"}"));
        return QStringLiteral("{\"name\":\"projects/garden-project/databases/(default)/documents/chapters/") + id + QStringLiteral("\",\"fields\":{\"v\":") + (v ? QStringLiteral("{\"arrayValue\":{\"values\":[") + l.join(u',') + QStringLiteral("]}}") : QStringLiteral("{\"nullValue\":null}")) + QStringLiteral("}}");
    }
    void correct(const QStringList &records, const QString &page = {}, const QString &next = {}) { files[database() + QStringLiteral("chapters") + page] = ("{\"documents\":[" + records.join(u',') + ']' + (next.isEmpty() ? QString() : QStringLiteral(",\"nextPageToken\":\"") + next + '"') + '}').toUtf8(); }
    BibleSite::Get get() const
    {
        return [files = files](const QUrl &u, qint64 limit, const StopSign &sign) -> BibleSite::Answer {
            sign.check();
            const QUrlQuery q(u);
            if (u.scheme() != u"https") qFatal("not secure");
            if (u.host() == u"firestore.googleapis.com" && !q.hasQueryItem(QStringLiteral("mask.fieldPaths"))) qFatal("names of readers are never asked for");
            const QString token = q.queryItemValue(QStringLiteral("pageToken"), QUrl::FullyDecoded), key = u.host() + u.path() + (token.isEmpty() ? QString() : u'#' + token);
            const auto d = files.contains(key) ? files.value(key) : files.value(key + u'/');
            if (d.isEmpty() && !files.contains(key)) return {404, {}};
            if (d.size() > limit) throw Failure(Failure::Kind::SiteTooLarge);
            return {200, d};
        };
    }
};

using Files = QList<std::pair<QString, QByteArray>>;
inline QString zipped(const Scratch &s, const Files &files, const QString &name)
{
    ZipWriter z(s(name));
    for (const auto &[n, d] : files) z.add(d, n);
    z.finish();
    return s(name);
}
/// The words of every slide in running order, box by box.
inline QList<QStringList> texts(const ProPresentation &p)
{
    QList<QStringList> out;
    for (const auto &s : p.sequence()) { QStringList l; for (const auto &e : s.cue.slide()->elements()) if (e.rtf()) l.append(plain::text(e)); out.append(l); }
    return out;
}

} // namespace amvon::tests
