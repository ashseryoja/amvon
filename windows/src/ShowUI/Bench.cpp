#include "Bench.h"
#include <QAbstractEventDispatcher>
#include <QFileInfo>
#include <QGuiApplication>
#include <QTimer>
#include <algorithm>
#include <cstdio>

namespace amvon {

QString Bench::Times::text(const QString &name, double wall) const
{
    auto s = all;
    std::sort(s.begin(), s.end());
    double sum = 0;
    for (const double v : s) sum += v;
    const auto over = [&](double ms) { return int(std::count_if(s.begin(), s.end(), [&](double v) { return v > ms; })); };
    const auto at = [&](double k) { return s.isEmpty() ? 0.0 : s[qMin(s.size() - 1, qsizetype(k * double(s.size())))]; };
    return QStringLiteral("%1 %2 times  middle %3 ms  99 of 100 under %4 ms  longest %5 ms  over 8 ms %6  over 16 ms %7%8")
        .arg(name.leftJustified(30)).arg(s.size(), 5).arg(at(0.5), 5, 'f', 2).arg(at(0.99), 5, 'f', 2).arg(at(1), 6, 'f', 2).arg(over(8.3)).arg(over(16.7))
        .arg(wall > 0 ? QStringLiteral("  %1 % of the time").arg(sum / wall * 100, 0, 'f', 0) : QString());
}
QQuickItem *Bench::board(QQuickItem *root)
{
    if (QByteArray(root->metaObject()->className()).startsWith("SlideBoard_QMLTYPE")) return qvariant_cast<QQuickItem *>(root->property("view"));
    for (auto *c : root->childItems()) if (auto *b = board(c)) return b;
    return nullptr;
}
double Bench::room(const QQuickItem *b) { return qMax(0.0, b->property("contentHeight").toDouble() - b->height()); }

Bench::Bench(ShowModel *m) : QObject(m), model(m)
{
    auto *loop = QAbstractEventDispatcher::instance();
    connect(loop, &QAbstractEventDispatcher::awake, this, [this] { busy.start(); });
    connect(loop, &QAbstractEventDispatcher::aboutToBlock, this, [this] { if (busy.isValid() && now) stretches.add(busy.nsecsElapsed() / 1e6); busy.invalidate(); });
    const auto scroll = [this](const QString &name) {
        return Part{name, 5, {}, [this](double t) { if (auto *b = board(model->window->contentItem())) b->setProperty("contentY", place(t, room(b))); }};
    };
    const auto step = [this](const QString &name) {
        auto last = std::make_shared<double>(0);
        return Part{name, 5, [last] { *last = 0; }, [this, last](double t) { if (t - *last > 0.4) { *last = t; model->step(1); } }};
    };
    parts = {{QStringLiteral("(getting ready)"), 5, {}, {}}, {QStringLiteral("still"), 2, {}, {}}, scroll(QStringLiteral("scroll, first time")), scroll(QStringLiteral("scroll again")), step(QStringLiteral("slides"))};
    for (const auto &list : model->context->workspace()->media.items()) for (const auto &i : list.items)
        if (i.kind == MediaItem::Kind::Video && QFileInfo::exists(i.path) && parts.size() < 6)
            parts << Part{QStringLiteral("(video starts)"), 2, [this, i] { model->context->commands()->run(Command::media(i)); }, {}} << Part{QStringLiteral("video, still"), 2, {}, {}} << scroll(QStringLiteral("video, scroll")) << step(QStringLiteral("video, slides"));
    connect(model->window, &QQuickWindow::frameSwapped, this, [this] {
        if (since.isValid() && now) frames.add(since.nsecsElapsed() / 1e6);
        since.start();
        if (now && now->frame) now->frame(clock.nsecsElapsed() / 1e9);
        if (model->window) model->window->update();
    }, Qt::QueuedConnection);
    QTimer::singleShot(0, this, &Bench::next);
    model->window->update();
}
void Bench::next()
{
    if (now && !now->name.startsWith(u'(')) {
        const double wall = clock.nsecsElapsed() / 1e6;
        std::printf("%s\n%s\n", qPrintable(stretches.text(now->name + QStringLiteral(", main thread"), wall)), qPrintable(frames.text(now->name + QStringLiteral(", frames"))));
        std::fflush(stdout);
    }
    if (parts.isEmpty()) { now.reset(); model->context->commands()->run(Command::clearAll()); QCoreApplication::quit(); return; }
    now = parts.takeFirst();
    stretches = {};
    frames = {};
    since.invalidate();
    clock.start();
    if (now->begin) now->begin();
    QTimer::singleShot(int(now->seconds * 1000), this, &Bench::next);
}

} // namespace amvon
