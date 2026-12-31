#include "Leaving.h"
#include <QGuiApplication>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSessionManager>

namespace amvon {

Leaving::Leaving(AppContext *c, QQuickWindow *w) : QObject(w), context(c), main(w)
{
    w->installEventFilter(this);
    connect(w, SIGNAL(answered(bool)), this, SLOT(answered(bool)));
    // The computer shuts down or the user signs out: there is no time for questions.
    connect(qApp, &QGuiApplication::commitDataRequest, this, [this](QSessionManager &) { agreed = true; context->saveAll(); }, Qt::DirectConnection);
}
std::optional<Leaving::Question> Leaving::question()
{
    // A field takes over what was typed when the keyboard leaves it.
    for (auto *w : QGuiApplication::topLevelWindows()) if (auto *q = qobject_cast<QQuickWindow *>(w)) if (auto *i = q->activeFocusItem(); i && (i->inherits("QQuickTextInput") || i->inherits("QQuickTextEdit"))) i->setFocus(false);
    const auto unsaved = context->saveAll();
    lost = unsaved.value(0);
    if (lost) return Question{unsaved.size() == 1 ? QStringLiteral("“%1” is not saved").arg(lost->name()) : QStringLiteral("%1 presentations are not saved").arg(unsaved.size()), lost->error(), QStringLiteral("Quit without saving")};
    const auto *live = context->live();
    const bool isSeen = live->audienceEnabled() && std::any_of(std::begin(allLayers), std::end(allLayers), [&](OutputLayer l) { return l != OutputLayer::Audio && live->isActive(l); });
    const auto plays = [&](OutputLayer l) { const auto p = context->playback ? context->playback->playback(l) : std::nullopt; return p && p->isPlaying; };
    QStringList why;
    if (live->isRecording()) why << QStringLiteral("The recording ends.");
    if (isSeen) why << QStringLiteral("The screens go dark.");
    if (plays(OutputLayer::Audio) || plays(OutputLayer::Media)) why << QStringLiteral("What plays now stops.");
    if (why.isEmpty()) return std::nullopt;
    return Question{QStringLiteral("Quit Amvon now?"), why.join(u' '), QStringLiteral("Quit")};
}
void Leaving::ask(const Question &q)
{
    // It may lie in the task bar while somebody quits from the icon beside the clock.
    if (main->windowStates() & Qt::WindowMinimized) main->showNormal();
    if (main->isVisible()) { main->raise(); main->requestActivate(); }
    QMetaObject::invokeMethod(main, "ask", Q_ARG(QVariant, q.title), Q_ARG(QVariant, q.detail), Q_ARG(QVariant, q.action));
}
void Leaving::leave() { if (const auto q = question()) ask(*q); else answered(true); }
bool Leaving::eventFilter(QObject *o, QEvent *e)
{
    if (o != main || e->type() != QEvent::Close || agreed) return false;
    const auto q = question();
    if (!q) return false;
    e->ignore();
    ask(*q);
    return true;
}
void Leaving::answered(bool quits)
{
    if (quits) { agreed = true; main->close(); return; }
    if (!lost || agreed) return;
    context->documents()->setCurrent(lost);
    context->ui()->setMode(QStringLiteral("show"));
}

} // namespace amvon
