#pragma once
#include "Bible.h"
#include "Interchange/Work.h"
#include <QUrl>

namespace amvon {

/// The text of a Bible website: the text it was published with, and what readers have corrected since.
struct SiteText {
    Bible bible, published;
    /// Records of corrections that make no sense. The website leaves them out too.
    int ignored = 0;
};

/// Reads the text of a website like bible-propresenter.vercel.app. GET requests only: nothing is written, nobody signs in, nothing about the user is sent.
class BibleSite {
public:
    struct Answer { int status = 0; QByteArray data; };
    /// An address and the most bytes to accept. Waits for the answer; called from several threads.
    using Get = std::function<Answer(const QUrl &, qint64, const StopSign &)>;
    static QString home() { return QStringLiteral("https://bible-propresenter.vercel.app"); }

    explicit BibleSite(const QString &typed, const Get &get = {});
    QUrl address;
    QString host() const { return address.host().isEmpty() ? address.toString() : address.host(); }
    /// Either everything arrives and makes sense, or it fails. Takes its time: not for the main thread.
    SiteText fetch(const ProgressReport &progress = {}, const StopSign &sign = {}) const;

    struct Index { struct Book { int number = 0; QString name; QList<int> verses; }; QList<Book> books; };
    /// The JSON inside `…AB.index={…};`. The script is never run.
    static Index index(const QByteArray &d, const QString &host = {});
    static QList<QStringList> chapters(const QByteArray &d, const Index::Book &b);
    /// `projectId` of the `firebase` block, if the website shares corrections.
    static QString project(const QString &page);
    static QString title(const QString &page);
    /// Puts a corrected chapter over the published one. No `verses` means the published text is back. False if the record makes no sense.
    static bool apply(const QString &id, const std::optional<QList<std::optional<QString>>> &verses, Bible &b);
private:
    QByteArray file(const QString &path, qint64 limit, const StopSign &sign) const;
    void corrections(const QString &project, SiteText &out, const StopSign &sign) const;
    Get get;
};

/// What differs between two versions of a translation.
struct BibleChanges {
    struct Change {
        QString book;
        int chapter = 0, verse = 0;
        QString title;
        /// Nothing where the verse is not in that version.
        std::optional<QString> before, after;
        bool operator==(const Change &) const = default;
    };
    QList<Change> verses, names;
    BibleChanges() = default;
    BibleChanges(const Bible &from, const Bible &to);
    bool isEmpty() const { return verses.isEmpty() && names.isEmpty(); }
    int chapters() const;
};
/// The part between the words two texts begin and end with alike.
struct WordDifference {
    struct Parts { QString start, middle, end; bool operator==(const Parts &) const = default; } before, after;
    WordDifference(const QString &a, const QString &b);
    bool operator==(const WordDifference &) const = default;
};

namespace web {
/// Reads a public file: HTTPS and GET only, with limits. Nothing is stored: no cookies, no cache. Waits for the answer.
BibleSite::Answer get(const QUrl &u, qint64 limit, const StopSign &sign);
}

} // namespace amvon
