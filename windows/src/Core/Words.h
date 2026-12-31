#pragma once
#include <QStringList>

namespace amvon {

/// What is typed into a search field. Case, accents and punctuation do not matter, and the words may come in any order.
class SearchText {
public:
    explicit SearchText(const QString &typed) : list(fold(typed).split(u' ', Qt::SkipEmptyParts)) {}
    const QStringList &words() const { return list; }
    /// Nothing to look for: everything fits.
    bool isEmpty() const { return list.isEmpty(); }
    bool matches(const QString &s) const { return isEmpty() || matchesFolded(fold(s)); }
    /// The same for a text that went through `fold` before, for long lists.
    bool matchesFolded(const QString &s) const;
    /// Letters and digits in lower case without accents, words parted by one space.
    static QString fold(const QString &s);
private:
    QStringList list;
};

/// How numbers are written everywhere: a point, no spaces between thousands, no zeros at the end.
namespace numbers {
QString text(double v, int decimals = 2);
}

/// This name, or with a number when it is taken.
QString freeName(const QString &base, const QStringList &used);

} // namespace amvon
