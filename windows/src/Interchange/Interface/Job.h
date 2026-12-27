#pragma once
#include "Interchange/Report.h"
#include "Interchange/Work.h"
#include <QElapsedTimer>
#include <QObject>
#include <QVariant>
#include <qqmlregistration.h>

namespace amvon {

/// A task the user is waiting for: progress while it runs, a report afterwards.
class Job : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(bool running READ isRunning NOTIFY changed)
    Q_PROPERTY(QString text READ text NOTIFY ticked)
    Q_PROPERTY(double part READ part NOTIFY ticked)
    /// “12 of 340”, or nothing while the end is not known.
    Q_PROPERTY(QString count READ count NOTIFY ticked)
    Q_PROPERTY(bool hasReport READ hasReport NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(bool cancelled READ wasCancelled NOTIFY changed)
    /// [{level, text, detail}], level as in `Report::Level`.
    Q_PROPERTY(QVariantList lines READ lines NOTIFY changed)
    Q_PROPERTY(QString location READ location NOTIFY changed)
    Q_PROPERTY(QString opens READ opens NOTIFY changed)
public:
    using Work = std::function<std::optional<Report>(const ProgressReport &, const StopSign &)>;
    using QObject::QObject;
    ~Job() override { sign.stop(); }
    /// `work` runs in another thread. `after` gets its report in the main one.
    void run(const QString &text, Work work, std::function<void(const Report &)> after = {});
    bool isRunning() const { return running; }
    QString text() const { return now.text; }
    double part() const { return now.total > 0 ? qBound(0.0, double(now.done) / double(now.total), 1.0) : -1; }
    QString count() const { return now.total > 0 ? counted(now.done) + QStringLiteral(" of ") + counted(now.total) : QString(); }
    bool hasReport() const { return report_.has_value(); }
    QString title() const { return report_ ? report_->title : QString(); }
    bool wasCancelled() const { return report_ && report_->cancelled; }
    QVariantList lines() const;
    QString location() const { return report_ ? report_->location : QString(); }
    QString opens() const { return report_ ? report_->opens : QString(); }
    const std::optional<Report> &report() const { return report_; }
    void setReport(const std::optional<Report> &r) { report_ = r; emit changed(); }
    Q_INVOKABLE void cancel() { sign.stop(); }
    /// Puts the report away.
    Q_INVOKABLE void close() { setReport({}); }
    Q_INVOKABLE void copyReport() const;
    Q_INVOKABLE void reveal() const;
signals:
    void changed();
    void ticked();
private:
    bool running = false;
    Progress now;
    std::optional<Report> report_;
    StopSign sign;
};

} // namespace amvon
