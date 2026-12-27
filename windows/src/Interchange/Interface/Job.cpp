#include "Job.h"
#include "Interchange/Shell.h"
#include <QClipboard>
#include <QGuiApplication>
#include <QPointer>
#include <mutex>

namespace amvon {

void Job::run(const QString &text, Work work, std::function<void(const Report &)> after)
{
    if (running) return;
    running = true; sign = {}; now = {text, 0, 0}; report_.reset();
    emit changed(); emit ticked();
    // Work may tell of every single file; the page is told twenty times a second.
    struct Last { std::mutex lock; QElapsedTimer clock; QString text; };
    const auto last = std::make_shared<Last>();
    const QPointer<Job> alive(this);
    const ProgressReport tell = [alive, last, sign = sign](const Progress &p) {
        sign.check();
        {
            const std::lock_guard guard(last->lock);
            if (last->clock.isValid() && last->clock.elapsed() < 50 && p.text == last->text) return;
            last->clock.start(); last->text = p.text;
        }
        QMetaObject::invokeMethod(QCoreApplication::instance(), [alive, p, sign] { if (alive && alive->running && !sign.isOn()) { alive->now = p; emit alive->ticked(); } }, Qt::QueuedConnection);
    };
    work::start([alive, work, after, tell, text, sign = sign] {
        std::optional<Report> r;
        auto failed = [&](const QString &why) { r = Report(text); r->add(Report::Level::Failed, QStringLiteral("It did not work"), why); };
        try { r = work(tell, sign); }
        catch (const Stopped &) { r = Report(text); r->cancelled = true; }
        catch (const Failure &e) { failed(e.text()); }
        catch (const std::exception &) { failed(QStringLiteral("There is not enough memory for this.")); }
        QMetaObject::invokeMethod(QCoreApplication::instance(), [alive, r, after] {
            if (!alive) return;
            alive->running = false; alive->now = {}; alive->report_ = r;
            if (r && after) after(*r);
            emit alive->changed(); emit alive->ticked();
        }, Qt::QueuedConnection);
    });
}
QVariantList Job::lines() const
{
    QVariantList l;
    if (report_) for (const auto &x : report_->lines) l.append(QVariantMap{{QStringLiteral("level"), int(x.level)}, {QStringLiteral("text"), x.text}, {QStringLiteral("detail"), x.detail}});
    return l;
}
void Job::copyReport() const { if (report_) QGuiApplication::clipboard()->setText(report_->text()); }
void Job::reveal() const { shell::reveal(location()); }

} // namespace amvon
