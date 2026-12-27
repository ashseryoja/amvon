#pragma once
#include <QDateTime>
#include <QHash>
#include <QMutex>
#include <QSet>
#include <QStringList>
#include <atomic>
#include <memory>

namespace amvon {

struct SearchHit {
    QString path, name;
    /// The slide whose words match and its number in group order; empty and 0 when only the name matches.
    QString cue;
    int slide = 0;
    QString snippet;
    int score = 0;
    bool operator==(const SearchHit &) const = default;
};

/// Names and words of every presentation in the libraries. Lives in memory and reads files again only when they changed. Safe on every thread.
class SearchIndex {
public:
    using Stop = std::shared_ptr<std::atomic_bool>;
    /// Case, accents and punctuation do not matter when searching; neither does ё.
    static QString fold(const QString &s);
    /// The words of an RTF text, read apart from the text cache the slides on the screen use.
    static QString words(const QByteArray &rtf);
    /// Which of these files belong to the announcements. Quick: it opens a file without reading its slides, and only when it changed.
    QSet<QString> announcements(const QStringList &paths, const Stop &stop = {});
    /// Reads what is new and forgets what is gone. False when it was stopped.
    bool update(const QStringList &paths, const Stop &stop = {});
    /// Every word must appear: in the name, or together on one slide, or spread over the song. Names come first.
    QList<SearchHit> search(const QString &query, int limit = 200) const;
    int count() const { QMutexLocker l(&lock); return int(entries.size()); }
    bool isComplete() const { return complete; }
private:
    struct Slide { QString cue, text, folded; };
    struct Entry { QDateTime stamp; qint64 size = -1; QString name, folded; std::shared_ptr<const QList<Slide>> slides; };
    struct Layer { QDateTime stamp; qint64 size = -1; bool announces = false; };
    static QString line(const QString &text, const QStringList &words, bool strict = false);
    mutable QMutex lock;
    QHash<QString, Entry> entries;
    QHash<QString, Layer> layers;
    std::atomic_bool complete = false;
};

} // namespace amvon
