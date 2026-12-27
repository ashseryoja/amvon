#pragma once
#include "BibleBooks.h"
#include "BibleSearch.h"
#include "Core/Feature.h"
#include "Core/Store.h"
#include "Interchange/Work.h"
#include <QMutex>

namespace amvon {

/// A moment as the Mac app writes it: seconds since the beginning of 2001.
struct Moment {
    double seconds = 0;
    static Moment now();
    QDateTime date() const;
    QJsonValue toJson() const { return seconds; }
    bool fromJson(const QJsonValue &j) { seconds = j.toDouble(); return j.isDouble(); }
    bool operator==(const Moment &) const = default;
};

struct BibleInfo {
    QUuid id = QUuid::createUuid();
    QString name, abbreviation, language;
    int books = 0, verses = 0;
    QString source, fingerprint;
    Moment added = Moment::now();
    /// Address of the website the text came from, and when it was last compared with it.
    std::optional<QString> site;
    std::optional<Moment> checked;
    template<class V, class S> static void fields(V &v, S &s)
    {
        v("id", s.id); v("name", s.name); v("abbreviation", s.abbreviation); v("language", s.language); v("books", s.books); v("verses", s.verses);
        v("source", s.source); v("fingerprint", s.fingerprint); v("added", s.added); v("site", s.site); v("checked", s.checked);
    }
    bool operator==(const BibleInfo &) const = default;
};
/// A translation in memory with its search index.
class LoadedBible {
public:
    LoadedBible(const BibleInfo &i, const Bible &b);
    const BibleInfo info;
    const Bible bible;
    const BibleSearch search;
    const BookFinder finder;
    const QList<BibleBook::Name> names;
};
using BibleText = std::shared_ptr<const LoadedBible>;

/// The translations the user has added, kept inside the workspace. What takes time may be called from any thread.
class BibleShelf : public QObject {
    Q_OBJECT
public:
    explicit BibleShelf(const QString &root, QObject *parent = nullptr);
    Store<BibleInfo> list;
    /// Puts a file into the Recycle Bin. Tests replace it, so that nothing of theirs ends up there.
    std::function<void(const QString &)> discard;

    struct Added { BibleInfo info; bool isNew = false; };
    Added add(const QString &path, const StopSign &sign = {});
    /// `site`: the address the text came from.
    Added add(const Bible &b, const QString &source, const QString &name = {}, const std::optional<QString> &site = {});
    /// Puts a newer text in the place of a translation. The old text goes to the Recycle Bin.
    void replace(const QUuid &id, const Bible &b);
    BibleText load(const QUuid &id);
    void noteChecked(const QUuid &id);
    /// The file goes to the Recycle Bin, so a translation removed by mistake can be put back.
    void remove(const QUuid &id);

    struct Packed { QByteArray data; QString fingerprint; };
    /// Exactly the bytes the Mac app writes, so the same text has the same fingerprint on both.
    static Packed pack(const Bible &b);
private:
    QString file(const QUuid &id) const { return folder + u'/' + text(id) + QStringLiteral(".json"); }
    QString folder;
    QMutex lock;
    QHash<QUuid, BibleText> loaded;
};

/// Passages shown at once are written as small presentations, so next, previous, stage screens and remotes work as with any other.
namespace passages {
constexpr int keep = 40;
PresentationDocument *open(const ProPresentation &p, AppContext &context, QString *error = nullptr);
}

} // namespace amvon
