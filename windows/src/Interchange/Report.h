#pragma once
#include "Core/Json.h"
#include <QList>
#include <QString>

namespace amvon {

/// What an import, export or restore did, in words for the user.
struct Report {
    enum class Level { Done, Note, Skipped, Failed };
    struct Line { Level level = Level::Done; QString text, detail; bool operator==(const Line &) const = default; };
    QString title;
    QList<Line> lines;
    bool cancelled = false;
    /// Where the result is, for “Show in File Explorer”.
    QString location;
    /// A new presentation to open.
    QString opens;
    explicit Report(const QString &title = {}) : title(title) {}
    void add(Level level, const QString &text, const QString &detail = {}) { lines.append({level, text, detail}); }
    int count(Level l) const { int n = 0; for (const auto &x : lines) n += x.level == l; return n; }
    QString text() const;
    bool operator==(const Report &) const = default;
};

/// What to do when something with the same name or identifier is already in the workspace.
enum class ConflictPolicy { Skip, Replace, KeepBoth };
QString title(ConflictPolicy p);
QString help(ConflictPolicy p);

/// “1,204”
QString counted(qint64 n);
QString plural(qint64 n, const char *one, const char *many = nullptr);
/// “3 copied, 12 already here”
QString tally(const QList<std::pair<int, QString>> &parts);
/// “1.4 MB”
QString byteSize(qint64 n);

/// Copies files without ever changing the original, and checks that the copy has the same bytes.
namespace safecopy {
enum class Outcome { Copied, Identical, Replaced, Kept };
struct Result { Outcome outcome = Outcome::Copied; QString path; bool operator==(const Result &) const = default; };
Result copy(const QString &source, const QString &folder, const QString &name, ConflictPolicy policy, const QString &backups);
/// Puts a dated copy of a file into Backups.
void keep(const QString &path, const QString &backups);
/// Moves a file or a folder to a free place on the same disk. A virus scanner may hold it for a moment, so it is tried for a second.
bool move(const QString &from, const QString &to);
QString stamp(const QDateTime &d = QDateTime::currentDateTime());
bool sameContent(const QString &a, const QString &b);
}

} // namespace amvon

AMVON_NAMES(amvon::ConflictPolicy, {ConflictPolicy::Skip, "skip"}, {ConflictPolicy::Replace, "replace"}, {ConflictPolicy::KeepBoth, "keepBoth"})
