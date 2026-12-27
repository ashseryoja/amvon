#pragma once
#include "Interchange/Bible/Bible.h"
#include "Interchange/Bible/BibleBooks.h"
#include "Interchange/DeckBuilder.h"
#include "Interchange/Work.h"
#include "Interchange/Zip.h"
#include "Tests.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>

// Neutral text in place of songs and translations: nothing here is taken from a real one.

namespace amvon::tests {

/// A folder that disappears with the test.
class Scratch {
    QTemporaryDir dir;
public:
    QString operator()(const QString &name = {}) const { return name.isEmpty() ? dir.path() : dir.path() + u'/' + name; }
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
    QStringList files(const QString &folder = {}) const { return QDir((*this)(folder)).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot, QDir::Name); }
};
inline QByteArray content(const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }

/// What a failing call says went wrong; nothing if it works.
template<class F> std::optional<Failure> failure(F f) { try { f(); } catch (const Failure &e) { return e; } return std::nullopt; }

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
