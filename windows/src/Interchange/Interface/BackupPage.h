#pragma once
#include "Core/RowList.h"
#include "Interchange/Backup.h"
#include <QObject>
#include <QTemporaryDir>
#include <QVariant>
#include <qqmlregistration.h>

namespace amvon {

class PagesModel;

/// The page “Backups”.
class BackupModel : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    /// Rows of {date, kind, size, foreign}; the key is the path.
    Q_PROPERTY(amvon::RowList *files READ files CONSTANT)
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(QString selected READ selected WRITE select NOTIFY changed)
    /// What could be put back: [{id, title, symbol, detail, names}].
    Q_PROPERTY(QVariantList parts READ parts NOTIFY changed)
    Q_PROPERTY(QStringList chosen READ chosenParts NOTIFY changed)
    Q_PROPERTY(QString same READ same NOTIFY changed)
    Q_PROPERTY(bool compared READ isCompared NOTIFY changed)
    Q_PROPERTY(QString problem READ problemText NOTIFY changed)
public:
    explicit BackupModel(PagesModel *p);
    Q_INVOKABLE void appear();
    Q_INVOKABLE void makeNow();
    Q_INVOKABLE void openFile();
    Q_INVOKABLE void openFolder();
    Q_INVOKABLE void toggle(const QString &id);
    Q_INVOKABLE void restore();
    Q_INVOKABLE void remove(const QString &path);
    Q_INVOKABLE void reveal(const QString &path);
    RowList *files() { return &list; }
    int count() const { return list.count(); }
    const QString &selected() const { return path; }
    void select(const QString &path);
    QVariantList parts() const;
    QStringList chosenParts() const { return QStringList(chosen.cbegin(), chosen.cend()); }
    QString same() const;
    bool isCompared() const { return result.has_value(); }
    const QString &problemText() const { return problem; }
signals:
    void changed();
private:
    void show();
    void compare();
    void take(const BackupFile &b, bool folder);
    std::optional<BackupFile> file(const QString &path) const;
    PagesModel *const pages;
    RowList list{{"date", "kind", "size", "foreign"}};
    std::optional<BackupFile> other;
    bool isFolder = false;
    std::unique_ptr<QTemporaryDir> packed;
    QString path, problem;
    std::optional<QList<backups::Part>> result;
    QSet<QString> chosen;
    int round = 0;
};

} // namespace amvon
