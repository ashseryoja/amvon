#pragma once
#include "Bible.h"
#include <QStringList>

namespace amvon {

/// The books of the Bible: identifiers used by the file formats, and names people type.
struct BibleBook {
    QString code, osis;
    /// The first name of each language is the full one.
    QStringList english, russian, armenian;
    QString name(const QString &language) const;
    QStringList names() const { return english + russian + armenian; }

    /// The first 66 in the order most formats number them.
    static const QList<BibleBook> &all();
    static const BibleBook *byCode(const QString &c);
    static const BibleBook *byOsis(const QString &c);
    /// Books numbered 1 to 66.
    static const BibleBook *number(int n) { return n >= 1 && n <= 66 ? &all()[n - 1] : nullptr; }

    using Name = std::pair<QString, QString>; ///< name, code
    /// Letters and digits only, without the words around a name: “Первое послание к Коринфянам” → “1коринфянам”.
    static QString key(const QString &s, bool keepsAll = false);
    /// The book with exactly this name or abbreviation.
    static QString alias(const QString &typed);
    /// The book meant by a typed name. A beginning is enough if it fits one book only; otherwise the candidates are returned.
    struct Meant { QString code; QStringList candidates; };
    static Meant find(const QString &typed, const QList<Name> &names = {});
};

/// Finds the book someone is typing, in any of the languages we know and in the words of the open translation.
class BookFinder {
public:
    struct Match {
        QString code;
        /// The name that was meant, when the translation itself calls the book differently.
        QString said;
        bool operator==(const Match &) const = default;
    };
    explicit BookFinder(const Bible &b);
    /// The likeliest first: an exact name or abbreviation, then every name that begins like this, in the order of the Bible.
    QList<Match> find(const QString &typed) const;
    /// What the same keys write with the other keyboard layout, English or Russian.
    static QString otherLayout(const QString &s);
    /// “1 Cor 13 4-7” is the name of a book and the numbers after it.
    static std::pair<QString, QString> split(const QString &s);
private:
    struct Book { QString code; QList<std::pair<QString, QString>> names; }; ///< key, name
    QList<Match> look(const QString &typed, const std::optional<QByteArray> &latin = {}, bool rare = false) const;
    QList<Book> books;
    bool isArmenian = false;
};

} // namespace amvon
