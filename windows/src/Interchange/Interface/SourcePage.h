#pragma once
#include "Interchange/ProPresenter/Import.h"
#include <QObject>
#include <QVariant>
#include <qqmlregistration.h>

namespace amvon {

class PagesModel;

/// The page “From ProPresenter”: a workspace of it, what is in it, and what of that is wanted.
class SourceModel : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    /// [{name, root}]
    Q_PROPERTY(QVariantList sources READ sources NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(bool ready READ isReady NOTIFY changed)
    Q_PROPERTY(QString problem READ problemText NOTIFY changed)
    /// [{name, count}] and [{id, title, symbol, count}]
    Q_PROPERTY(QVariantList libraries READ libraries NOTIFY changed)
    Q_PROPERTY(QVariantList parts READ parts NOTIFY changed)
    Q_PROPERTY(QString nothing READ nothing NOTIFY changed)
    Q_PROPERTY(QStringList chosenLibraries READ chosenLibraries NOTIFY optionsChanged)
    Q_PROPERTY(QList<int> chosenParts READ chosenParts NOTIFY optionsChanged)
    Q_PROPERTY(int policy READ policy WRITE setPolicy NOTIFY optionsChanged)
    Q_PROPERTY(QString policyHelp READ policyHelp NOTIFY optionsChanged)
    /// Empty when there is nothing to ask.
    Q_PROPERTY(QString media READ media NOTIFY changed)
    Q_PROPERTY(QString macros READ macros NOTIFY changed)
    Q_PROPERTY(bool hasLooks READ hasLooks NOTIFY changed)
    Q_PROPERTY(bool copiesMedia READ copiesMedia WRITE setCopiesMedia NOTIFY optionsChanged)
    Q_PROPERTY(bool usesLiveLook READ usesLiveLook WRITE setUsesLiveLook NOTIFY optionsChanged)
    Q_PROPERTY(bool createsMacros READ createsMacros WRITE setCreatesMacros NOTIFY optionsChanged)
    Q_PROPERTY(QString note READ note NOTIFY changed)
public:
    explicit SourceModel(PagesModel *p) : pages(p) {}
    /// Looks in the usual places, once.
    Q_INVOKABLE void find();
    Q_INVOKABLE void choose();
    Q_INVOKABLE void use(const QString &root);
    Q_INVOKABLE void toggleLibrary(const QString &name);
    Q_INVOKABLE void togglePart(int id);
    Q_INVOKABLE void start();

    QVariantList sources() const;
    QString name() const { return source ? source->name() : QString(); }
    bool isReady() const { return inventory.has_value(); }
    const QString &problemText() const { return problem; }
    QVariantList libraries() const;
    QVariantList parts() const;
    QString nothing() const;
    QStringList chosenLibraries() const { return options.libraries ? QStringList(options.libraries->cbegin(), options.libraries->cend()) : QStringList(); }
    QList<int> chosenParts() const { QList<int> l; for (const auto c : options.categories) l.append(int(c)); return l; }
    int policy() const { return int(options.policy); }
    void setPolicy(int v) { options.policy = ConflictPolicy(v); emit optionsChanged(); }
    QString policyHelp() const { return help(options.policy); }
    QString media() const;
    QString macros() const;
    bool hasLooks() const { return inventory && inventory->counts.value(propresenter::Category::Looks) > 0; }
    bool copiesMedia() const { return options.copiesMedia; }
    void setCopiesMedia(bool v) { options.copiesMedia = v; emit optionsChanged(); }
    bool usesLiveLook() const { return options.usesLiveLook; }
    void setUsesLiveLook(bool v) { options.usesLiveLook = v; emit optionsChanged(); }
    bool createsMacros() const { return options.createsMissingMacros; }
    void setCreatesMacros(bool v) { options.createsMissingMacros = v; emit optionsChanged(); }
    QString note() const;
    propresenter::Options options;
signals:
    void changed();
    void optionsChanged();
private:
    int count(propresenter::Category c) const;
    void read();
    PagesModel *const pages;
    QList<propresenter::Source> all;
    std::optional<propresenter::Source> source;
    std::optional<propresenter::Inventory> inventory;
    QString problem;
    bool looked = false;
};

} // namespace amvon
