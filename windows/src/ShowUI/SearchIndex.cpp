#include "SearchIndex.h"
#include "Core/Workspace.h"
#include "ProFormat/Pro.h"
#include <QFile>
#include <QFileInfo>
#include <algorithm>

namespace amvon {

QString SearchIndex::fold(const QString &s)
{
    QString out;
    out.reserve(s.size());
    bool gap = false;
    // Decomposed, an accent is a letter of its own that can be left out. ß and the like become what they are typed as.
    const QString d = s.normalized(QString::NormalizationForm_KD).toCaseFolded();
    for (const QChar c : d) {
        if (c.isMark()) continue;
        if (c.isLetterOrNumber() || c.isSurrogate()) { if (gap && !out.isEmpty()) out += u' '; gap = false; out += c; }
        else if (c != u'\'' && c != u'’' && c != u'ʼ') gap = true;
    }
    return out;
}

/// Letters of the old one-byte code pages that songs may come in.
static QChar letter(uchar c, int page)
{
    static const char16_t west[32] = {0x20AC, 0x81, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x8D, 0x017D, 0x8F, 0x90, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x9D, 0x017E, 0x0178};
    if (c < 0x80) return QChar(char16_t(c));
    if (page == 1251) {
        if (c >= 0xC0) return QChar(char16_t(0x0410 + c - 0xC0));
        static const QHash<uchar, char16_t> more{{0xA8, 0x0401}, {0xB8, 0x0451}, {0xAA, 0x0404}, {0xBA, 0x0454}, {0xB2, 0x0406}, {0xB3, 0x0456}, {0xAF, 0x0407}, {0xBF, 0x0457}, {0xA5, 0x0490}, {0xB4, 0x0491}, {0xA1, 0x040E}, {0xA2, 0x045E}, {0x85, 0x2026}, {0x91, 0x2018}, {0x92, 0x2019}, {0x93, 0x201C}, {0x94, 0x201D}, {0x96, 0x2013}, {0x97, 0x2014}, {0xAB, 0x00AB}, {0xBB, 0x00BB}, {0xB9, 0x2116}, {0xA0, 0x00A0}};
        return QChar(more.value(c, u' '));
    }
    return QChar(c < 0xA0 ? west[c - 0x80] : char16_t(c));
}
QString SearchIndex::words(const QByteArray &d)
{
    if (!d.startsWith("{\\rtf")) return QString::fromUtf8(d).trimmed();
    struct State { bool skip = false; int uc = 1, page = 1252; };
    QList<State> stack{State()};
    QHash<int, int> pages; // of fonts
    QString out;
    bool inFonts = false;
    int fontsDepth = 0, font = 0, pending = 0;
    auto add = [&](QChar c) { if (!stack.last().skip) out += c; };
    static const QSet<QByteArray> hidden{"fonttbl", "colortbl", "expandedcolortbl", "stylesheet", "info", "pict", "listtable", "listoverridetable", "header", "footer", "listtext", "generator", "themedata", "object"};
    for (qsizetype i = 0; i < d.size();) {
        const char ch = d[i++];
        if (ch == '{') { stack.append(stack.last()); if (d.mid(i, 2) == "\\*") stack.last().skip = true; }
        else if (ch == '}') { if (inFonts && stack.size() == fontsDepth) inFonts = false; if (stack.size() > 1) stack.removeLast(); }
        else if (ch == '\\' && i < d.size()) {
            const char n = d[i];
            if (n == '\'') { const auto h = QByteArray::fromHex(d.mid(i + 1, 2)); i += 3; if (pending) --pending; else add(letter(h.isEmpty() ? uchar('?') : uchar(h[0]), stack.last().page)); }
            else if (n == '\n' || n == '\r') { ++i; add(u'\n'); }
            else if (!((n >= 'a' && n <= 'z') || (n >= 'A' && n <= 'Z'))) { ++i; if (n == '\\' || n == '{' || n == '}') { if (pending) --pending; else add(QLatin1Char(n)); } else if (n == '~') add(u' '); }
            else {
                const qsizetype from = i;
                while (i < d.size() && ((d[i] >= 'a' && d[i] <= 'z') || (d[i] >= 'A' && d[i] <= 'Z'))) ++i;
                const QByteArray w = d.mid(from, i - from);
                const qsizetype digits = i;
                if (i < d.size() && d[i] == '-') ++i;
                while (i < d.size() && d[i] >= '0' && d[i] <= '9') ++i;
                const int number = d.mid(digits, i - digits).toInt();
                if (i < d.size() && d[i] == ' ') ++i;
                if (w == "fonttbl") { inFonts = true; fontsDepth = int(stack.size()); }
                if (hidden.contains(w)) stack.last().skip = true;
                else if (w == "par" || w == "line" || w == "sect" || w == "page") add(u'\n');
                else if (w == "tab" || w == "cell") add(u' ');
                else if (w == "emdash" || w == "endash") add(u'–');
                else if (w == "lquote" || w == "rquote") add(u'’');
                else if (w == "u") { add(QChar(char16_t(number))); pending = stack.last().uc; }
                else if (w == "uc") stack.last().uc = number;
                else if (w == "ansicpg") stack.last().page = number;
                else if (w == "f") { if (inFonts) font = number; else if (pages.contains(number)) stack.last().page = pages.value(number); }
                else if (w == "fcharset" && inFonts && number == 204) pages.insert(font, 1251);
            }
        }
        else if (ch == '\n' || ch == '\r') {}
        else if (pending) --pending;
        else add(letter(uchar(ch), stack.last().page));
    }
    return out.trimmed();
}

QSet<QString> SearchIndex::announcements(const QStringList &paths, const Stop &stop)
{
    QSet<QString> out;
    for (const auto &path : paths) {
        if (stop && stop->load()) break;
        const QFileInfo i(path);
        if (!i.exists()) continue;
        const auto stamp = i.lastModified();
        const qint64 size = i.size();
        { QMutexLocker l(&lock); if (const auto k = layers.constFind(path); k != layers.constEnd() && k->stamp == stamp && k->size == size) { if (k->announces) out.insert(files::standard(path)); continue; } }
        const auto data = files::read(path);
        const bool on = data && ProPresentation::isAnnouncement(*data);
        QMutexLocker l(&lock);
        layers.insert(path, {stamp, size, on});
        if (on) out.insert(files::standard(path));
    }
    return out;
}
bool SearchIndex::update(const QStringList &paths, const Stop &stop)
{
    { const QSet<QString> wanted(paths.begin(), paths.end()); QMutexLocker l(&lock); entries.removeIf([&](const auto &e) { return !wanted.contains(e.key()); }); }
    for (const auto &path : paths) {
        if (stop && stop->load()) return false;
        const QFileInfo i(path);
        if (!i.exists()) continue;
        const auto stamp = i.lastModified();
        const qint64 size = i.size();
        { QMutexLocker l(&lock); if (const auto k = entries.constFind(path); k != entries.constEnd() && k->stamp == stamp && k->size == size) continue; }
        const QString name = i.completeBaseName();
        auto slides = std::make_shared<QList<Slide>>();
        if (const auto data = files::read(path)) if (const auto p = ProPresentation::parse(*data))
            for (const auto &step : p->sequence(QString())) {
                QStringList words;
                if (const auto s = step.cue.slide()) for (const auto &e : s->elements()) if (const auto rtf = e.rtf()) if (const QString t = SearchIndex::words(*rtf); !t.isEmpty()) words.append(t);
                if (words.isEmpty()) continue;
                const QString all = words.join(u'\n');
                slides->append({step.cue.id(), all, fold(all)});
            }
        QMutexLocker l(&lock);
        entries.insert(path, {stamp, size, name, fold(name), slides});
    }
    complete = true;
    return true;
}
QList<SearchHit> SearchIndex::search(const QString &query, int limit) const
{
    const QString q = fold(query);
    const QStringList words = q.split(u' ', Qt::SkipEmptyParts);
    if (words.isEmpty()) return {};
    QHash<QString, Entry> all;
    { QMutexLocker l(&lock); all = entries; }
    QList<SearchHit> hits;
    auto everyWord = [&](const QString &folded) { return std::all_of(words.begin(), words.end(), [&](const QString &w) { return folded.contains(w); }); };
    for (auto i = all.constBegin(); i != all.constEnd(); ++i) {
        const Entry &e = *i;
        const bool inName = everyWord(e.folded);
        SearchHit hit{i.key(), e.name, {}, 0, {}, 0};
        if (inName) hit.score = e.folded == q ? 1000 : e.folded.startsWith(q) ? 900 : e.folded.contains(q) ? 800 : 700;
        int exact = -1, best = -1;
        for (int k = 0; k < e.slides->size(); ++k) {
            const QString &f = e.slides->at(k).folded;
            if (f.contains(q)) { exact = best = k; break; }
            if (best < 0 && everyWord(f)) best = k;
        }
        if (best >= 0) {
            hit.cue = e.slides->at(best).cue;
            hit.slide = best + 1;
            hit.snippet = line(e.slides->at(best).text, words);
            hit.score = qMax(hit.score, exact >= 0 ? 500 : 400);
        } else if (!inName) {
            if (!std::all_of(words.begin(), words.end(), [&](const QString &w) { return e.folded.contains(w) || std::any_of(e.slides->begin(), e.slides->end(), [&](const Slide &s) { return s.folded.contains(w); }); })) continue;
            hit.score = 200;
            for (const auto &s : *e.slides) if (hit.snippet = line(s.text, words, true); !hit.snippet.isEmpty()) break;
        }
        hits.append(hit);
    }
    std::sort(hits.begin(), hits.end(), [](const SearchHit &a, const SearchHit &b) { return a.score != b.score ? a.score > b.score : a.name != b.name ? files::before(a.name, b.name) : a.path < b.path; });
    return hits.mid(0, limit);
}
QString SearchIndex::line(const QString &text, const QStringList &words, bool strict)
{
    QString best;
    int most = -1;
    for (const auto &raw : text.split(u'\n')) {
        const QString l = raw.trimmed();
        if (l.isEmpty()) continue;
        const QString f = fold(l);
        const int n = int(std::count_if(words.begin(), words.end(), [&](const QString &w) { return f.contains(w); }));
        if (n > most) { most = n; best = l; }
    }
    return strict && most <= 0 ? QString() : best;
}

} // namespace amvon
