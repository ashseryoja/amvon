#pragma once
#include "Interchange/Bible/BibleSearch.h"
#include <QAbstractListModel>
#include <qqmlregistration.h>

namespace amvon {

/// A place in the text: one verse, or some that follow each other in a chapter.
struct VerseSpot {
    QString book;
    int chapter = 1, from = 1, to = 1;
    bool holds(int verse) const { return from <= verse && verse <= to; }
    bool isSameChapter(const VerseSpot &o) const { return book == o.book && chapter == o.chapter; }
    bool operator==(const VerseSpot &) const = default;
};

/// The verses of the open chapter. Only what is different is told, so nothing on the page moves when a verse is chosen or shown.
class VerseList : public QAbstractListModel {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    enum Role { Number = Qt::UserRole + 1, Label, Words, Chosen, Live, Part, Picked };
    struct State {
        std::optional<VerseSpot> chosen, live;
        /// “2 of 3”, for a long verse on the screen.
        QString part;
        /// Nothing: no places are being gathered.
        std::optional<QList<VerseSpot>> picked;
        bool operator==(const State &) const = default;
    };
    using QAbstractListModel::QAbstractListModel;
    int count() const { return int(verses.size()); }
    void show(const VerseSpot &chapter, const Bible::Chapter &v, const State &s);
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : count(); }
    QVariant data(const QModelIndex &i, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    /// The last row that begins at this verse or before it.
    int row(int verse) const;
signals:
    void countChanged();
    /// Another chapter is here.
    void replaced();
private:
    QVariant value(const Bible::Verse &v, int role, const State &s) const;
    VerseSpot chapter;
    Bible::Chapter verses;
    State state;
};

/// Verses found by their words.
class HitList : public QAbstractListModel {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    enum Role { Title = Qt::UserRole + 1, Words, Chosen, Live, Picked };
    struct State {
        int chosen = 0;
        std::optional<VerseSpot> live;
        std::optional<QList<VerseSpot>> picked;
        bool operator==(const State &) const = default;
    };
    using QAbstractListModel::QAbstractListModel;
    int count() const { return int(hits.size()); }
    void show(const QList<BibleSearch::Hit> &h, const QString &query, const Bible *b, const State &s);
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : count(); }
    QVariant data(const QModelIndex &i, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
signals:
    void countChanged();
    void replaced();
private:
    QVariant value(int row, int role, const State &s) const;
    QList<BibleSearch::Hit> hits;
    QStringList titles;
    QString query;
    State state;
};

namespace spots {
/// All verses of `s` are among these places.
bool has(const VerseSpot &s, const QList<VerseSpot> &list);
/// Adds a place or takes it out again. Verses next to each other make one place; taking one out of the middle leaves two.
QList<VerseSpot> toggled(const VerseSpot &s, const QList<VerseSpot> &list);
}

} // namespace amvon
