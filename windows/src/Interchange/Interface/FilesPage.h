#pragma once
#include "Core/RowList.h"
#include "Interchange/Files/FileImport.h"
#include <QObject>
#include <QUrl>
#include <QVariant>
#include <qqmlregistration.h>

namespace amvon {

class PagesModel;

/// The page “Files”: a pile of files to import.
class FilesModel : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    /// Rows of {name, path, title, symbol, unusable}.
    Q_PROPERTY(amvon::RowList *files READ files CONSTANT)
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(bool hasText READ hasText NOTIFY changed)
    Q_PROPERTY(bool hasPowerPoint READ hasPowerPoint NOTIFY changed)
    Q_PROPERTY(bool hasPictures READ hasPictures NOTIFY changed)
    /// Files that may already be in the workspace.
    Q_PROPERTY(bool hasReady READ hasReady NOTIFY changed)
    Q_PROPERTY(bool hasOptions READ hasOptions NOTIFY changed)
public:
    explicit FilesModel(PagesModel *p) : pages(p) {}
    Q_INVOKABLE void appear();
    Q_INVOKABLE void choose();
    Q_INVOKABLE void chooseFolder();
    Q_INVOKABLE void drop(const QList<QUrl> &urls);
    Q_INVOKABLE void remove(const QString &path);
    Q_INVOKABLE void clear();
    Q_INVOKABLE void start();
    void add(const QStringList &paths, std::function<void()> then = {});
    RowList *files() { return &list; }
    int count() const { return list.count(); }
    QStringList paths() const;
    bool hasText() const { return kinds.contains(int(fileimport::Kind::Text)); }
    bool hasPowerPoint() const { return kinds.contains(int(fileimport::Kind::PowerPoint)); }
    bool hasPictures() const { return kinds.contains(int(fileimport::Kind::Picture)); }
    bool hasReady() const { return kinds.contains(int(fileimport::Kind::Presentation)) || kinds.contains(int(fileimport::Kind::Bundle)); }
    bool hasOptions() const { return hasText() || hasPowerPoint() || hasPictures() || hasReady(); }
signals:
    void changed();
private:
    void take(const QList<RowList::Row> &rows);
    PagesModel *const pages;
    RowList list{{"name", "path", "title", "symbol", "unusable"}};
    QHash<QString, int> kindOf;
    QSet<int> kinds;
};

} // namespace amvon
