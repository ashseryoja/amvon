#pragma once
#include "Interchange/Bible/BiblePlace.h"
#include "Interchange/Bible/BibleSearch.h"
#include <QAbstractListModel>
#include <qqmlregistration.h>

namespace amvon {

/// The verses of the open chapter. Only what is different is told, so nothing on the page moves when a verse is chosen or shown.
class VerseList : public QAbstractListModel {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    enum Role { Number = Qt::UserRole + 1, Label, Words, Chosen, Live, Part, Picked };
    struct State {
        std::optional<BiblePlace> chosen, live;
        /// “2 of 3”, for a long verse on the screen.
        QString part;
        /// Nothing: no places are being gathered.
        std::optional<QList<BiblePlace>> picked;
        bool operator==(const State &) const = default;
    };
    using QAbstractListModel::QAbstractListModel;
    int count() const { return int(verses.size()); }
    void show(const BiblePlace &chapter, const Bible::Chapter &v, const State &s);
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
    BiblePlace chapter;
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
        std::optional<BiblePlace> live;
        std::optional<QList<BiblePlace>> picked;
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

} // namespace amvon
