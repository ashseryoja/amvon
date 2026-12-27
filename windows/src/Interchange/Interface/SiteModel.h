#pragma once
#include "Interchange/Bible/BibleShelf.h"
#include "Interchange/Bible/BibleSite.h"
#include <QObject>
#include <QVariant>
#include <qqmlregistration.h>

namespace amvon {

class BibleModel;

/// Takes a translation from a website, or compares one with it. Nothing changes until the user confirms. In QML: `Bible.site`.
class SiteModel : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(bool open READ isOpen NOTIFY changed)
    /// 0 the address, 1 loading, 2 compared.
    Q_PROPERTY(int step READ stepIndex NOTIFY changed)
    Q_PROPERTY(QString progress READ progressText NOTIFY ticked)
    Q_PROPERTY(double part READ part NOTIFY ticked)
    Q_PROPERTY(QString count READ count NOTIFY ticked)
    Q_PROPERTY(QString problem READ problemText NOTIFY changed)
    Q_PROPERTY(bool saving READ isSaving NOTIFY changed)
    /// The translation being compared. Empty when a new one is taken.
    Q_PROPERTY(QString target READ targetName NOTIFY changed)
    Q_PROPERTY(QString name READ textName NOTIFY changed)
    Q_PROPERTY(QString size READ textSize NOTIFY changed)
    Q_PROPERTY(QString summary READ summary NOTIFY changed)
    Q_PROPERTY(int differences READ differences NOTIFY changed)
    Q_PROPERTY(QString ignored READ ignoredText NOTIFY changed)
    /// [{title, before: [start, middle, end], after: […]}]; an empty list where the verse is missing.
    Q_PROPERTY(QVariantList rows READ rows NOTIFY changed)
public:
    enum class Step { Address, Loading, Compared };
    explicit SiteModel(BibleModel *b) : bible(b) {}
    ~SiteModel() override { sign.stop(); }
    /// Replaced in tests.
    BibleSite::Get get;

    Q_INVOKABLE void start();
    /// Compares the open translation with the website it came from.
    Q_INVOKABLE void checkFirst();
    void check(const BibleInfo &i);
    Q_INVOKABLE void close();
    /// Back to the address, or out if nothing was asked.
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void load();
    Q_INVOKABLE void confirm();

    bool isOpen() const { return open_; }
    Step step() const { return step_; }
    const QString &problemText() const { return problem; }
    const std::optional<BibleInfo> &targeted() const { return target; }
    const std::optional<std::pair<SiteText, BibleChanges>> &compared() const { return result; }
    bool isSaving() const { return saving; }
signals:
    void changed();
    void ticked();
private:
    void fail(const QString &why);
    int stepIndex() const { return int(step_); }
    QString progressText() const { return now.text; }
    double part() const { return now.total > 0 ? qBound(0.0, double(now.done) / double(now.total), 1.0) : -1; }
    QString count() const;
    QString targetName() const { return target ? target->name : QString(); }
    QString textName() const;
    QString textSize() const;
    QString summary() const;
    int differences() const { return result ? int(result->second.verses.size() + result->second.names.size()) : 0; }
    QString ignoredText() const;
    QVariantList rows() const;

    BibleModel *const bible;
    bool open_ = false, saving = false, busy = false;
    Step step_ = Step::Address;
    Progress now;
    QString problem;
    std::optional<BibleInfo> target;
    std::optional<std::pair<SiteText, BibleChanges>> result;
    StopSign sign;
};

} // namespace amvon
