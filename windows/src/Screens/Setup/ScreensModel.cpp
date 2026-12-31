#include "ScreensModel.h"
#include "Render/LiveValues.h"
#include "Render/SlideParts.h"
#include <QJSEngine>
#include <QPointer>

namespace amvon::setup {

static QPointer<ScreensModel> theOne;
ScreensModel *ScreensModel::instance() { return theOne; }
ScreensModel *ScreensModel::create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(theOne, QJSEngine::CppOwnership); return theOne; }

ScreensModel::ScreensModel(AppContext *c, OutputController *o, LookController *l, Store<ScreensPreferences> *p, QObject *parent) : QObject(parent), context(c), outputs(o), lookController(l), preferences(p),
    screenList(c->workspace()->screens, QStringLiteral("screen"), l->undo), layoutList(c->workspace()->stageLayouts, QStringLiteral("layout"), l->undo), maskList(c->workspace()->masks, QStringLiteral("mask"), l->undo)
{
    theOne = this;
    // Offered once; deleting them all is respected.
    if (!settings().hasStartingLayouts) {
        editSettings([](auto &s) { s.hasStartingLayouts = true; });
        if (c->workspace()->stageLayouts.items().isEmpty()) c->workspace()->stageLayouts.set(StageValues::builtIn());
    }
    connect(p, &StoreBase::changed, this, &ScreensModel::settingsChanged);
    connect(o, &OutputController::identifyingChanged, this, &ScreensModel::identifyingChanged);
    screensPage = std::make_unique<ScreensPage>(this);
    looksPage = std::make_unique<LooksPage>(this);
    stagePage = std::make_unique<StagePage>(this);
    masksPage = std::make_unique<MasksPage>(this);
}
ScreensModel::~ScreensModel() = default;
QVariantMap ScreensModel::speed() const
{
    const auto s = RenderStatistics::summary();
    const QString none = QStringLiteral("Nothing drawn yet");
    const auto ms = [](double v) { return QString::number(v, 'f', 1); };
    return {{QStringLiteral("draw"), s.count ? ms(s.slowestDraw) + QStringLiteral(" ms, in the background") : none},
            {QStringLiteral("main"), s.count ? ms(s.slowestMain) + QStringLiteral(" ms of a 16.7 ms frame") : none},
            {QStringLiteral("isLate"), s.count && s.slowestMain > 16.7}};
}
void ScreensModel::open(const QString &s) { setSection(s); context->ui()->openWindow(QStringLiteral("screens")); }

// MARK: Screens

QString ScreensModel::freeSignalName() const
{
    QStringList used;
    for (const auto &s : screenList.items()) for (const auto &t : s.outputs) if (isNDI(t)) used.append(t.kind.name);
    return freeName(QStringLiteral("Amvon"), used);
}
QUuid ScreensModel::addScreen(bool isStage, const Destination &to, const ScreenSpec::Arrangement &a, const std::optional<ProSize> &size)
{
    ScreenSpec s;
    s.name = to.kind == Destination::Kind::NDI ? QStringLiteral("NDI signal") : isStage ? QStringLiteral("Stage") : QStringLiteral("Audience");
    s.isStage = isStage;
    if (a.type != ScreenSpec::Arrangement::Type::Single) {
        if (a.type == ScreenSpec::Arrangement::Type::Mirror) s.outputs.append(OutputTarget());
        rearrange(s, a);
    }
    if (size) fill(s, *size);
    send(s, 0, to);
    screen = s.id;
    return screenList.add(s);
}
std::optional<QUuid> ScreensModel::duplicateScreen(const QUuid &id)
{
    std::optional<QUuid> copy;
    undo()->step([&] {
        copy = screenList.duplicate(id, [](ScreenSpec &s) { for (auto &t : s.outputs) { t.kind = {}; t.displayUUID.reset(); } });
        if (copy) lookController->changeAll(QStringLiteral("Duplicate screen"), [&](LookSpec &l) { if (l.screens.contains(id)) l.screens.insert(*copy, l.screens.value(id)); });
    });
    return copy;
}
void ScreensModel::deleteScreen(const QUuid &id)
{
    const auto *s = screenList.find(id);
    if (!s) return;
    QList<ScreenSpec> peers;
    for (const auto &x : screenList.items()) if (x.isStage == s->isStage) peers.append(x);
    if (screen == id) screen = neighbour(peers, id).value_or(QUuid());
    outputs->setPattern(std::nullopt, id);
    undo()->step([&] {
        screenList.remove(id);
        lookController->changeAll(QStringLiteral("Delete screen"), [&](LookSpec &l) { l.screens.remove(id); });
    });
}

// MARK: Lists

void ScreensModel::move(const QString &list, const QString &id, const QString &before)
{
    const auto to = before.isEmpty() ? std::nullopt : std::optional(QUuid(before));
    if (list == u"screen") screenList.moveBefore(QUuid(id), to);
    else if (list == u"look") lookController->list.moveBefore(QUuid(id), to);
    else if (list == u"layout") layoutList.moveBefore(QUuid(id), to);
    else if (list == u"mask") maskList.moveBefore(QUuid(id), to);
}
void ScreensModel::ask(const QString &name, const QString &why, std::function<void()> run)
{
    auto all = [this, name, run] { run(); say(QStringLiteral("Deleted “%1”.").arg(name)); };
    if (why.isEmpty()) { all(); return; }
    deletion = all;
    emit asking(name, why);
}
void ScreensModel::remove(const QString &list, const QString &word)
{
    const QUuid id(word);
    const auto &air = outputs->plan().items;
    if (list == u"screen") {
        const auto *s = screenList.find(id);
        const bool isSeen = std::any_of(air.begin(), air.end(), [&](const auto &i) { return i.key.screen == id; });
        if (s) ask(s->name, isSeen ? QStringLiteral("It is on air. Its output goes dark.") : QString(), [this, id] { deleteScreen(id); });
    } else if (list == u"look") {
        const auto *l = lookController->list.find(id);
        if (l && lookController->list.canDelete()) ask(l->name, {}, [this, id] { looksPage->leave(id); lookController->remove(id); });
    } else if (list == u"layout") {
        const auto *l = layoutList.find(id);
        const bool isSeen = std::any_of(air.begin(), air.end(), [&](const auto &i) { return i.isStage && StageValues::layout(i.key.screen, *context->workspace()).id == id; });
        if (l) ask(l->name, isSeen ? QStringLiteral("The people on stage see it now. They get the first layout instead.") : QString(), [this, id] { if (layout == id) layout = neighbour(layoutList.items(), id).value_or(QUuid()); layoutList.remove(id); });
    } else if (list == u"mask") {
        const auto *m = maskList.find(id);
        const auto look = lookController->current();
        const bool isSeen = std::any_of(air.begin(), air.end(), [&](const auto &i) { return !i.isStage && look.screen(i.key.screen).mask == id; });
        if (m) ask(m->name, isSeen ? QStringLiteral("It is on air. The screens that use it are no longer covered.") : QString(), [this, id] { if (mask == id) mask = neighbour(maskList.items(), id).value_or(QUuid()); maskList.remove(id); });
    }
}

} // namespace amvon::setup
