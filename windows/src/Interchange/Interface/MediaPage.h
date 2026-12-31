#pragma once
#include "Core/RowList.h"
#include "Interchange/Media/Relink.h"
#include <QObject>
#include <qqmlregistration.h>

namespace amvon {

class PagesModel;

/// The page “Missing media”.
class MediaModel : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(bool scanned READ isScanned NOTIFY changed)
    /// Rows of {name, path, use, uses, symbol, chosen, label, matches}; matches: [{title, path}].
    Q_PROPERTY(amvon::RowList *missing READ missing CONSTANT)
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(int total READ total NOTIFY changed)
    Q_PROPERTY(int chosen READ chosenCount NOTIFY changed)
    /// Files outside the workspace.
    Q_PROPERTY(int outside READ outsideCount NOTIFY changed)
    Q_PROPERTY(QString summary READ summary NOTIFY changed)
    Q_PROPERTY(QString outsideSize READ outsideSize NOTIFY changed)
    Q_PROPERTY(QString note READ note NOTIFY changed)
public:
    explicit MediaModel(PagesModel *p) : pages(p) {}
    /// The list is on the screen without anything to show: looks for it if nobody did yet, or files were linked since. Not when somebody stopped the search.
    Q_INVOKABLE void appear();
    Q_INVOKABLE void scanNow();
    Q_INVOKABLE void search();
    Q_INVOKABLE void pick(const QString &id);
    /// An empty path leaves the file as it is.
    Q_INVOKABLE void choose(const QString &id, const QString &path);
    Q_INVOKABLE void relink();
    Q_INVOKABLE void gather();
    void searchIn(const QStringList &folders);
    bool isScanned() const { return scan.has_value(); }
    RowList *missing() { return &list; }
    int count() const { return list.count(); }
    int total() const { return scan ? int(scan->items.size()) : 0; }
    int chosenCount() const { return int(map.size()); }
    int outsideCount() const { return away; }
    QString summary() const;
    QString outsideSize() const { return byteSize(awayBytes); }
    QString note() const;
signals:
    void changed();
private:
    void show();
    void drop();
    PagesModel *const pages;
    RowList list{{"name", "path", "use", "uses", "symbol", "chosen", "label", "matches"}};
    std::optional<MediaScan> scan;
    QHash<QString, QList<MediaSearch::Match>> matches;
    relinker::Map map;
    int searched = 0, away = 0;
    bool isStale = true;
    qint64 awayBytes = 0;
};

} // namespace amvon
